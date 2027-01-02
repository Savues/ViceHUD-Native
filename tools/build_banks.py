"""Build compact PS5 bank-fingerprint lookup table (vicehud_banks.vhb) from read-only Veyra staged-2026.12.7 DB.
Never modifies source databases.
Format VHB1 (little-endian):
  Header (16B): 'VHB1', bank_count(u32), stream_map_count(u32), reserved(u32)
  BankRec[bank_count] (16B each):
    bank_val(u64), prio(u8), flags(u8: bit0=radio_zero_parent, bit1=has_ord_alias), stream_count(u16), pad(u32)
  StreamMap[stream_map_count] (8B each, sorted by (stream_id, bank_idx, ord_hint)):
    stream_id(u32), bank_idx(u16), ord_hint(u16: 0xffff if none else ordinal)
"""
import argparse, sqlite3, struct, time
from pathlib import Path
from collections import defaultdict

ROOT = Path(__file__).resolve().parents[1]
DB = ROOT.parent / "GameSub-TV-Data/veyra-db/staged-2026.12.7/GameSub"
OUT = ROOT / "local/vicehud_banks.vhb"

def one(folder, pat):
    f, = folder.rglob(pat)
    return f.resolve().as_uri() + "?mode=ro"

def uri_of(p: Path):
    return p.resolve().as_uri() + "?mode=ro"

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--db", type=Path, default=DB)
    ap.add_argument("--output", type=Path, default=OUT)
    ap.add_argument("--override-police", type=Path, default=None)
    ap.add_argument("--override-npc", type=Path, default=None)
    ap.add_argument("--override-radio", type=Path, default=None)
    args = ap.parse_args()
    db_root = args.db
    out_path = args.output

    t0 = time.time()
    banks = {}        # (prio, bank_val, flags_parent) -> bank_idx
    bank_list = []    # list of [bank_val, prio, flags, set_of_sids]
    entries = set()   # (stream_id, bank_idx, ord_hint)

    def get_bank(prio, bank_hex, has_zero_parent=False):
        bval = int(bank_hex, 16)
        k = (prio, bval, has_zero_parent)
        idx = banks.get(k)
        if idx is None:
            idx = len(bank_list)
            banks[k] = idx
            bank_list.append([bval, prio, 1 if has_zero_parent else 0, set()])
        return idx

    def add_police_aid(aid: str):
        p = aid.split("_")
        if len(p) >= 3 and p[0] == "audio":
            try:
                sid = int(p[2], 16)
            except ValueError:
                return False
            ord_h = 0xffff
            if len(p) >= 4 and p[3].startswith("s") and p[3][1:].isdigit():
                ord_h = int(p[3][1:])
            bi = get_bank(0, p[1], False)
            if ord_h != 0xffff:
                bank_list[bi][2] |= 2
            bank_list[bi][3].add(sid)
            entries.add((sid, bi, ord_h))
            return True
        return False

    # 1. Police (prio = 0)
    c = sqlite3.connect(one(db_root / "police", "*tracks.sqlite"), uri=True)
    pol_sub = uri_of(args.override_police) if args.override_police else one(db_root / "police", "*subtitles.zh-Hans.sqlite")
    c.execute("ATTACH DATABASE ? AS subs", (pol_sub,))
    valid_cids = {r[0] for r in c.execute("SELECT DISTINCT audio_id FROM subs.subtitle_cue WHERE length(trim(zh))>0")}
    seen_cids = set()
    for aid, cid in c.execute("SELECT source_asset_id, canonical_source_id FROM source_aliases"):
        if cid not in valid_cids:
            continue
        seen_cids.add(cid)
        add_police_aid(aid)
    # Also include newly added canonical audio_<bank>_<sid> police cues not yet in old source_aliases (e.g. v1.1.0+ Zero Mile / v1.4.0)
    extra_direct = 0
    for cid in valid_cids - seen_cids:
        if add_police_aid(cid):
            extra_direct += 1
    if extra_direct:
        print(f"Police: indexed {extra_direct} direct audio_<bank>_<sid> cues beyond old source_aliases")
    c.close()

    # 2. NPC (prio = 1)
    c = sqlite3.connect(one(db_root / "npc", "fingerprints.sqlite"), uri=True)
    npc_sub = uri_of(args.override_npc) if args.override_npc else one(db_root / "npc", "*subtitles.zh-Hans.sqlite")
    c.execute("ATTACH DATABASE ? AS subs", (npc_sub,))
    valid_ids = {r[0] for r in c.execute("SELECT DISTINCT audio_id FROM subs.subtitle_cue WHERE length(trim(zh))>0")}
    for (aid,) in c.execute("SELECT id FROM tracks"):
        if aid not in valid_ids:
            continue
        p = aid.split("_")
        if len(p) == 3 and p[0] == "audio":
            try:
                sid = int(p[2], 16)
            except ValueError:
                continue
            bi = get_bank(1, p[1], False)
            bank_list[bi][3].add(sid)
            entries.add((sid, bi, 0xffff))
    c.close()

    # 3. Radio (prio = 2)
    c = sqlite3.connect(one(db_root / "radio", "*tracks.sqlite"), uri=True)
    rad_sub = uri_of(args.override_radio) if args.override_radio else one(db_root / "radio", "*subtitles.zh-Hans.sqlite")
    c.execute("ATTACH DATABASE ? AS subs", (rad_sub,))
    valid_ids = {r[0] for r in c.execute("SELECT DISTINCT audio_id FROM subs.subtitle_cue WHERE length(trim(zh))>0")}
    for (aid,) in c.execute("SELECT id FROM tracks"):
        if aid not in valid_ids:
            continue
        p = aid.split("_")
        if len(p) == 3 and p[0] == "audio":
            try:
                sid = int(p[2], 16)
            except ValueError:
                continue
            bi = get_bank(2, p[1], False)
            bank_list[bi][3].add(sid)
            entries.add((sid, bi, 0xffff))
        elif len(p) == 4 and p[0] == "audio" and p[2] == "00000000":
            try:
                sid = int(p[3], 16)
            except ValueError:
                continue
            bi = get_bank(2, p[1], True)
            bank_list[bi][3].add(sid)
            entries.add((sid, bi, 0xffff))
    c.close()

    sorted_entries = sorted(entries)
    assert len(bank_list) < 65535, "too many banks"

    out_path.parent.mkdir(parents=True, exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(struct.pack("<4sIII", b"VHB1", len(bank_list), len(sorted_entries), 0))
        for bval, prio, flg, sset in bank_list:
            f.write(struct.pack("<QBBHI", bval, prio, flg, min(65535, len(sset)), 0))
        for sid, bi, ord_h in sorted_entries:
            f.write(struct.pack("<IHH", sid, bi, ord_h))

    sz = out_path.stat().st_size
    print(f"Wrote {out_path} ({sz/1048576:.2f} MiB) in {time.time()-t0:.2f}s: {len(bank_list)} banks, {len(sorted_entries)} stream entries")

if __name__ == "__main__":
    main()
