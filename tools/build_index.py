"""Build an offline, block-compressed ViceHUD index from read-only local databases."""
import argparse
from collections import defaultdict
from contextlib import closing
from itertools import groupby
import json
from pathlib import Path
import re
import sqlite3
import struct
import tempfile
import zlib

from audit_keys import DB, ROOT, one

KINDS = ("police", "npc", "radio", "music")
HEADER = struct.Struct("<8sIIII")
U32 = struct.Struct("<I")
LIMIT = 256 * 1024


def db(folder, pattern):
    return closing(sqlite3.connect(one(folder, pattern), uri=True))


def field(value):
    data = (value or "").encode("utf-8")
    if b"\0" in data:
        raise ValueError("Embedded NUL")
    return struct.pack("<H", len(data)) + data


def mappings(root, overrides=None):
    overrides = overrides or {}
    candidates = defaultdict(set)
    with db(root/"police","unified.tracks.sqlite") as c:
        for src, dst in c.execute("SELECT source_asset_id,canonical_source_id FROM source_aliases WHERE source_asset_id<>canonical_source_id"):
            candidates["0"+src].add(dst)
    with db(root/"npc","fingerprints.sqlite") as c:
        for raw, in c.execute("SELECT info FROM tracks"):
            data = json.loads(raw)
            for voice in data.get("voice_hashes") or []:
                if int(voice,16):
                    candidates["1"+voice].add(data["bank"])
    with db(root/"music","tracks.sqlite") as c:
        for asset, raw in c.execute("SELECT id,info FROM tracks"):
            for key in (asset,(json.loads(raw).get("game_recording") or {}).get("sound_hash")):
                if key and len(key)==8 and int(key,16):
                    candidates["3"+key].add(asset)
    ov_music = overrides.get("music")
    if ov_music:
        with closing(sqlite3.connect(ov_music.resolve().as_uri() + "?mode=ro", uri=True)) as c:
            for (asset,) in c.execute("SELECT DISTINCT audio_id FROM subtitle_cue"):
                if asset and len(asset) == 8:
                    try:
                        if int(asset, 16):
                            candidates["3" + asset].add(asset)
                    except ValueError:
                        pass
    return candidates


def _quote_ident(col: str) -> str:
    return '"' + col.replace('"', '""') + '"'


def resolve_subtitle_columns(conn: sqlite3.Connection, kind: str, text_column: str | None = None):
    cols_lower = {row[1].lower(): row[1] for row in conn.execute("PRAGMA table_info(subtitle_cue)")}
    if text_column:
        actual = cols_lower.get(text_column.lower())
        if not actual:
            raise ValueError(
                f"Requested --text-column '{text_column}' not found in '{kind}' subtitle_cue "
                f"(available: {sorted(cols_lower.values())})"
            )
        txt_col = actual
    else:
        candidates = [cols_lower[c] for c in ("zh", "text", "tr", "translation") if c in cols_lower]
        if not candidates:
            raise ValueError(
                f"No localized subtitle text column found in '{kind}' subtitle_cue "
                f"(expected one of zh/text/tr/translation; available: {sorted(cols_lower.values())})"
            )
        if len(candidates) > 1:
            raise ValueError(
                f"Ambiguous subtitle text columns {candidates} in '{kind}' subtitle_cue; "
                f"specify --text-column <name>"
            )
        txt_col = candidates[0]
    src_col = cols_lower.get("src")
    spk_col = cols_lower.get("speaker")
    return txt_col, src_col, spk_col


def validate_unique_overrides(overrides: dict[str, Path]) -> None:
    by_path: dict[Path, list[str]] = defaultdict(list)
    for kind, path in overrides.items():
        if path:
            by_path[Path(path).resolve()].append(kind)
    dups = {str(p): ks for p, ks in by_path.items() if len(ks) > 1}
    if dups:
        raise ValueError(f"Ambiguous SQLite matched multiple channels: {dups}")


def compile_index(root, out, overrides=None, tag="Veyra-2026.12.7", text_column=None):
    if tag != "Veyra-2026.12.7" and not tag.startswith("Veyra-2026.12.7:"):
        raise ValueError(
            f"Incompatible VHI tag '{tag}': must equal 'Veyra-2026.12.7' or start with 'Veyra-2026.12.7:' "
            f"(required by core/index.cpp for cross-version ELF compatibility)"
        )
    overrides = overrides or {}
    validate_unique_overrides(overrides)
    links = mappings(root, overrides=overrides)
    conflicts = {k:sorted(v) for k,v in links.items() if len(v)!=1}
    if conflicts:
        raise ValueError(f"Ambiguous metadata: {conflicts}")
    directory = bytearray(field(tag))
    for key, values in sorted(links.items()):
        directory.extend(field(key)+field(next(iter(values))))
    blocks = 0
    block = bytearray()
    first = None
    stats = dict(tag=tag,
                 overrides={k: str(v) for k, v in overrides.items() if v},
                 alias_counts={k:sum(x.startswith(str(i)) for x in links)
                               for i,k in enumerate(KINDS)},
                 channels={})
    out.write(bytes(HEADER.size))

    def flush():
        nonlocal blocks
        if not block:
            return
        packed = zlib.compress(block,6)
        directory.extend(field(first)+struct.pack("<II",len(packed),len(block)))
        out.write(packed)
        blocks += 1
        block.clear()

    for i,kind in enumerate(KINDS):
        info = dict(assets=0,cues=0,empty_zh=0,clamped_overlaps=0,untranslated=[])
        stats["channels"][kind] = info
        ov = overrides.get(kind)
        sub_ctx = closing(sqlite3.connect(ov.resolve().as_uri() + "?mode=ro", uri=True)) if ov else db(root/kind,"*subtitles.zh-Hans.sqlite")
        with sub_ctx as c:
            txt_col, src_col, spk_col = resolve_subtitle_columns(
                c, kind, text_column=(text_column if ov else None)
            )
            info["source"] = str(ov) if ov else "default:zh-Hans"
            info["text_column"] = txt_col
            src_expr = _quote_ident(src_col) if src_col else "''"
            spk_expr = _quote_ident(spk_col) if spk_col else "''"
            txt_expr = _quote_ident(txt_col)
            rows = c.execute(f"SELECT audio_id,a,b,{spk_expr},{txt_expr},{src_expr} FROM subtitle_cue ORDER BY audio_id,a,b")
            for asset, group in groupby(rows, lambda row:row[0]):
                key = str(i)+asset
                cues = bytearray()
                previous = count = translated = 0
                for _,a,b,role,text,src in group:
                    start,end = round(a*1000),round(b*1000)
                    if not asset or a<0:
                        raise ValueError(f"Invalid timeline {kind} {asset} {start}..{end}")
                    if start < previous:
                        if previous - start <= 50 and end > previous:
                            start = previous
                            info["clamped_overlaps"] += 1
                        else:
                            raise ValueError(f"Invalid timeline {kind} {asset} {start}..{end} (prev={previous})")
                    if end <= start:
                        raise ValueError(f"Invalid timeline {kind} {asset} {start}..{end}")
                    previous = end
                    if not text or not text.strip():
                        text = ""
                        info["empty_zh"] += 1
                    else:
                        text = text.replace("\r\n", " ").replace("\n", " ").replace("\r", " ")
                        translated += 1
                    if src:
                        src = src.replace("\r\n", " ").replace("\n", " ").replace("\r", " ")
                    cues.extend(struct.pack("<II",start,end)+field(role)+field(text)+field(src))
                    count += 1
                if not translated:
                    info["untranslated"].append(asset)
                record = field(key)+U32.pack(count)+cues
                if len(record)>LIMIT:
                    raise ValueError(f"Oversized track {asset}")
                if len(block)+len(record)>LIMIT:
                    flush()
                if not block:
                    first=key
                block.extend(record)
                info["assets"]+=1
                info["cues"]+=count
        flush()
        print(kind,info,flush=True)
    out.write(directory)
    stats.update(blocks=blocks,bytes=out.tell(),directory_bytes=len(directory))
    out.seek(0)
    out.write(HEADER.pack(b"VHUD01LE",len(directory),zlib.crc32(directory),blocks,len(links)))
    return stats


CHANNEL_FILE_HINTS = {
    "police": ("police_unified", "police"),
    "npc":    ("npc_ambient", "npc"),
    "radio":  ("radio_audio", "radio"),
    "music":  ("music",),
}


def _matches_channel_filename(name_lower: str, hints: tuple[str, ...]) -> bool:
    tokens = set(re.split(r"[^a-z0-9]+", name_lower))
    for h in hints:
        if "_" in h:
            if h in name_lower:
                return True
        elif h in tokens:
            return True
    return False


def discover_lang_overrides(lang_dir: Path, lang: str) -> dict[str, Path]:
    found: dict[str, Path] = {}
    candidates = sorted(p for p in lang_dir.rglob("*.sqlite") if p.is_file())
    lang_l = lang.lower()
    for kind, hints in CHANNEL_FILE_HINTS.items():
        matches = [
            p for p in candidates
            if _matches_channel_filename(p.name.lower(), hints)
            and (f".{lang_l}." in p.name.lower() or f"_{lang_l}." in p.name.lower() or p.name.lower().endswith(f".{lang_l}.sqlite"))
        ]
        if len(matches) == 1:
            found[kind] = matches[0]
        elif len(matches) > 1:
            raise ValueError(f"Multiple SQLites matched channel '{kind}' for lang '{lang}': {matches}")

    validate_unique_overrides(found)
    return found


if __name__=="__main__":
    parser=argparse.ArgumentParser()
    parser.add_argument("--db",type=Path,default=DB)
    parser.add_argument("--output",type=Path,default=ROOT/"local/vicehud.vhi")
    parser.add_argument("--tag",default=None)
    parser.add_argument("--lang",default=None,help="Optional language code (e.g. zh-Hant, ko, ja, ru); auto-sets tag to Veyra-2026.12.7:<lang>")
    parser.add_argument("--lang-dir",type=Path,default=None,help="Directory containing localized *.sqlite files to auto-discover for --lang")
    parser.add_argument("--allow-partial-lang",action="store_true",help="Allow missing channels in --lang-dir / non-zh-Hans builds to fall back to zh-Hans")
    parser.add_argument("--text-column",default=None,help="Explicit subtitle_cue column name for localized text (auto-detects zh/text/tr/translation case-insensitively)")
    for k in KINDS:
        parser.add_argument(f"--override-{k}",type=Path,default=None)
    args=parser.parse_args()
    if args.output.suffix!=".vhi":
        parser.error("Expected .vhi output")
    overrides = {}
    if args.lang_dir:
        if not args.lang:
            parser.error("--lang-dir requires --lang (e.g. --lang ko)")
        if not args.lang_dir.is_dir():
            parser.error(f"--lang-dir does not exist or is not a directory: {args.lang_dir}")
        overrides.update(discover_lang_overrides(args.lang_dir, args.lang))
    for k in KINDS:
        ov = getattr(args, f"override_{k}")
        if ov:
            overrides[k] = ov
    try:
        validate_unique_overrides(overrides)
    except ValueError as e:
        parser.error(str(e))
    missing = [k for k in KINDS if k not in overrides]
    if (args.lang_dir or (args.lang and args.lang.lower() != "zh-hans")) and missing and not args.allow_partial_lang:
        parser.error(
            f"Missing localized SQLite databases for channels {missing} (lang={args.lang}). "
            f"Provide them via --lang-dir / --override-<channel>, or pass --allow-partial-lang to fall back to zh-Hans."
        )
    tag = args.tag
    if not tag:
        tag = f"Veyra-2026.12.7:{args.lang}" if (args.lang and args.lang != "zh-Hans") else "Veyra-2026.12.7"
    args.output.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=args.output.parent) as work:
        temp=Path(work)/"catalog.vhi"
        with temp.open("wb") as out:
            report=compile_index(args.db,out,overrides=overrides,tag=tag,text_column=args.text_column)
        temp.replace(args.output)
    args.output.with_suffix(".json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf8")
    print(report["bytes"],"bytes in",report["blocks"],"blocks (tag=",tag,")")
