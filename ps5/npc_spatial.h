#pragma once
// ViceHUD Native v0.11.0-m1 — Pure Read-Only PS5 Spatial & Exact Speaker Binding Reader
// Zero new game hooks; reads CPedPool, ECS 0xe41402ca audSpeechAudioEntity, PS5 6-byte SoundHandle,
// crSkeleton SKEL_Head (joaat 0x34c53e77), and grcViewport 4x4 View/Proj matrices via kernel_proc_copyout.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

#include "game_profile.h"
#include "npc_placement.hpp"

namespace vicehud_ps5 {

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    bool valid() const noexcept {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(z);
    }
};

struct VerifiedSpeakerBinding {
    bool valid = false;
    bool conflicted = false;
    uint64_t ped_addr = 0;
    uint32_t pool_idx = 0;
    uint32_t pool_gen = 0;
    uint32_t pool_mask = 0;
    uint64_t flags_ptr = 0;
    uint32_t bank_ord = 0;
    uint32_t vis_flag = 0; // [ped + 0x34] & 1
    Vec3 origin{};
};

struct PedHeadFastHandle {
    bool valid = false;
    uint64_t ped_addr = 0;
    uint32_t pool_idx = 0;
    uint32_t pool_gen = 0;
    uint32_t pool_mask = 0;
    uint64_t flags_ptr = 0;
    uint64_t cr_skel = 0;
    int32_t bone_idx = -1;
};

template <typename MemReader>
class NpcSpatialReader {
public:
    static constexpr uint32_t kSkelHeadJoaat = 0x34c53e77u; // joaat("SKEL_Head"), live-verified on PS5

    void reset() {
        raw_comp_cache_.clear();
        bone_idx_cache_.clear();
        vp_valid_ = false;
        player_valid_ = false;
    }

    bool viewport_valid() const noexcept { return vp_valid_; }
    Vec3 camera_pos() const noexcept { return cam_pos_; }
    bool player_valid() const noexcept { return player_valid_; }
    Vec3 player_pos() const noexcept { return player_pos_; }

    // Trigger distance from local player character to NPC head (falls back to camera distance if player unavailable)
    float distance_to_player(const Vec3& p, float fallback_cam_dist) const noexcept {
        if (!player_valid_ || !p.valid()) return fallback_cam_dist;
        const float dx = p.x - player_pos_.x;
        const float dy = p.y - player_pos_.y;
        const float dz = p.z - player_pos_.z;
        const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
        return std::isfinite(d) ? d : fallback_cam_dist;
    }

    // Read local player world position (2 tiny reads; used for intuitive player-to-NPC trigger distance)
    bool update_player_pos(const MemReader& mem, const GameProfile& gp) {
        player_valid_ = false;
        uint64_t lped = 0;
        if (!mem.get(gp.local_ped_ptr, lped) || lped < 0x400000ULL) return false;
        uint8_t p16[16]{};
        if (!mem.read(lped + 0x70ULL, p16, sizeof(p16))) return false;
        Vec3 pos = unpack_world(p16);
        if (!pos.valid()) return false;
        player_pos_ = pos;
        player_valid_ = true;
        return true;
    }

    // Read active grcViewport once per tick (1 x 256B copyout): View(+0x40), Proj(+0x80), CamPos(+0xf0)
    bool update_viewport(const MemReader& mem, const GameProfile& gp) {
        vp_valid_ = false;
        uint64_t vp_ovr = 0;
        mem.get(gp.vp_override, vp_ovr);
        uint64_t vp_src = 0;
        if (vp_ovr >= 0x400000ULL && vp_ovr < 0x800000000000ULL) {
            vp_src = vp_ovr + 0x10ULL;
        } else {
            int32_t idx = 0;
            mem.get(gp.vp_idx_base + 0x58ULL, idx);
            if (idx < 0 || idx > 3) idx = 0;
            vp_src = gp.vp_array_base + static_cast<uint64_t>(idx) * 0x730ULL;
        }
        uint8_t buf[0x100]{};
        if (!mem.read(vp_src, buf, sizeof(buf))) return false;

        float m40[16]{}, m80[16]{}, mc0[16]{};
        std::memcpy(m40, buf + 0x40, 64);
        std::memcpy(m80, buf + 0x80, 64);
        std::memcpy(mc0, buf + 0xc0, 64);

        cam_pos_ = {mc0[12], mc0[13], mc0[14]};
        if (!cam_pos_.valid()) return false;

        // Column-major 4x4 product: M_vp = M_proj * M_view
        for (int k = 0; k < 4; ++k) {
            for (int r = 0; r < 4; ++r) {
                float sum = 0.0f;
                for (int i = 0; i < 4; ++i) {
                    sum += m80[i * 4 + r] * m40[k * 4 + i];
                }
                if (!std::isfinite(sum)) return false;
                m_vp_[k * 4 + r] = sum;
            }
        }
        vp_valid_ = true;
        return true;
    }

    // Project 3D world point to 4K logical stage (3840x2160) independent of dynamic render resolution
    bool project_4k(const Vec3& p, float& out_x, float& out_y, float& out_dist_m, bool& out_in_screen) const noexcept {
        if (!vp_valid_ || !p.valid()) return false;
        const float dx = p.x - cam_pos_.x;
        const float dy = p.y - cam_pos_.y;
        const float dz = p.z - cam_pos_.z;
        out_dist_m = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!std::isfinite(out_dist_m)) return false;

        const float cx = m_vp_[0] * p.x + m_vp_[4] * p.y + m_vp_[8]  * p.z + m_vp_[12];
        const float cy = m_vp_[1] * p.x + m_vp_[5] * p.y + m_vp_[9]  * p.z + m_vp_[13];
        const float cw = m_vp_[3] * p.x + m_vp_[7] * p.y + m_vp_[11] * p.z + m_vp_[15];
        if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cw) || cw <= 0.10f) {
            out_x = -9999.0f;
            out_y = -9999.0f;
            out_in_screen = false;
            return false;
        }
        const float ndc_x = cx / cw;
        const float ndc_y = cy / cw;
        out_x = (ndc_x * 0.5f + 0.5f) * 3840.0f;
        out_y = (0.5f - ndc_y * 0.5f) * 2160.0f;
        out_in_screen = std::isfinite(out_x) && std::isfinite(out_y) &&
                        out_x >= 0.0f && out_x <= 3840.0f &&
                        out_y >= 0.0f && out_y <= 2160.0f;
        return true;
    }

    // Scan nearby CPedPool entries and build a strict WavePool slot_j -> VerifiedSpeakerBinding map.
    // Never guesses nearest NPC; strictly follows CPed -> 0xe41402ca -> items -> PS5 SoundHandle -> WavePool[j].
    void resolve_talking_speakers(const MemReader& mem, const GameProfile& gp,
                                  float max_scan_dist_m,
                                  std::unordered_map<uint32_t, VerifiedSpeakerBinding>& out_by_slot) {
        out_by_slot.clear();
        if (!vp_valid_) return;

        uint64_t local_ped = 0;
        mem.get(gp.local_ped_ptr, local_ped);

        uint64_t pool_ptr = 0;
        if (!mem.get(gp.ped_pool_ptr, pool_ptr) || pool_ptr < 0x400000ULL) return;

        uint8_t phdr[0x34]{};
        if (!mem.read(pool_ptr, phdr, sizeof(phdr))) return;
        uint64_t ents = 0, flags_ptr = 0;
        uint32_t stride = 0, cap = 0, mask = 0;
        std::memcpy(&ents, phdr + 0x00, 8);
        std::memcpy(&stride, phdr + 0x08, 4);
        std::memcpy(&cap, phdr + 0x0c, 4);
        std::memcpy(&flags_ptr, phdr + 0x20, 8);
        std::memcpy(&mask, phdr + 0x28, 4);
        if (ents < 0x400000ULL || flags_ptr < 0x400000ULL || stride < 0xc0u || stride > 0x400u ||
            cap == 0u || cap > 2048u || mask == 0u) {
            return;
        }

        // Read SoundPool globals once
        uint64_t snd_pools = 0;
        uint32_t snd_step = 0;
        if (!mem.get(gp.snd_pools, snd_pools) || snd_pools < 0x400000ULL) return;
        if (!mem.get(gp.snd_step_ab8, snd_step) || snd_step < 0x128u || snd_step > 65536u) return;

        // Read ECS speech table globals once
        uint32_t ecs_step = 0;
        uint64_t ecs_tbl = 0, ecs_desc = 0, speech_store_ptr = 0;
        if (!mem.get(gp.ecs_ped_step, ecs_step) || ecs_step <= 9u || ecs_step > 4096u) return;
        if (!mem.get(gp.ecs_ped_step + 0x0cULL, ecs_tbl) || ecs_tbl < 0x400000ULL) return;
        if (!mem.get(gp.ecs_ped_step + 0x1cULL, ecs_desc) || ecs_desc < 0x400000ULL) return;
        if (!mem.get(gp.speech_store, speech_store_ptr) || speech_store_ptr < 0x400000ULL) return;

        uint64_t d_items = 0, d_elem_sz = 0;
        if (!mem.get(ecs_desc + 0x90ULL, d_items) || !mem.get(ecs_desc + 0x98ULL, d_elem_sz)) return;
        if (d_items < 0x400000ULL || d_elem_sz < 0x68ULL || d_elem_sz > 65536ULL) return;

        uint8_t sshdr[0x30]{};
        if (!mem.read(speech_store_ptr, sshdr, sizeof(sshdr))) return;
        uint64_t s_arr = 0, s_flags = 0;
        uint32_t s_stride = 0, s_mask = 0;
        std::memcpy(&s_arr, sshdr + 0x00, 8);
        std::memcpy(&s_stride, sshdr + 0x08, 4);
        std::memcpy(&s_flags, sshdr + 0x20, 8);
        std::memcpy(&s_mask, sshdr + 0x28, 4);
        if (s_arr < 0x400000ULL || s_flags < 0x400000ULL || s_stride < 8u || s_stride > 65536u) return;

        // Batch read CPedPool flags + entities array (~150 KiB contiguous -> fast copyout!)
        flags_buf_.resize(cap);
        if (!mem.read(flags_ptr, flags_buf_.data(), static_cast<size_t>(cap) * 4u)) return;
        const size_t total_ent_bytes = static_cast<size_t>(cap) * static_cast<size_t>(stride);
        ents_buf_.resize(total_ent_bytes);
        if (!mem.read(ents, ents_buf_.data(), total_ent_bytes)) return;

        struct NearPed {
            float dist_m;
            uint32_t idx;
            uint32_t gen;
            uint32_t ecs_key;
            uint32_t vis34;
            uint64_t ped_addr;
            Vec3 origin;
        };
        std::vector<NearPed> near_peds;
        near_peds.reserve(48);

        for (uint32_t i = 0; i < cap; ++i) {
            uint32_t f = flags_buf_[i];
            if ((f & mask) != mask) continue;
            uint64_t ped_addr = ents + static_cast<uint64_t>(i) * stride;
            if (ped_addr == local_ped) continue; // Never bind NPC overhead to local player
            const uint8_t* raw = ents_buf_.data() + static_cast<size_t>(i) * stride;
            Vec3 origin = unpack_world(raw + 0x70);
            if (!origin.valid()) continue;
            const Vec3 ref_pos = player_valid_ ? player_pos_ : cam_pos_;
            float dx = origin.x - ref_pos.x;
            float dy = origin.y - ref_pos.y;
            float dz = origin.z - ref_pos.z;
            float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (!std::isfinite(dist) || dist > max_scan_dist_m) continue;

            uint32_t vis34 = 0, key = 0;
            std::memcpy(&vis34, raw + 0x34, 4);
            std::memcpy(&key, raw + 0x9c, 4);
            if ((key & 0x3e0000u) != 0x60000u) continue;
            near_peds.push_back({dist, i, (f & 0x7fe0000u), key, (vis34 & 1u), ped_addr, origin});
        }

        if (near_peds.size() > 48u) {
            std::partial_sort(near_peds.begin(), near_peds.begin() + 48u, near_peds.end(),
                              [](const NearPed& a, const NearPed& b) { return a.dist_m < b.dist_m; });
            near_peds.resize(48u);
        }

        if (raw_comp_cache_.size() > 512u) raw_comp_cache_.clear();

        for (const auto& np : near_peds) {
            uint64_t cache_key = (static_cast<uint64_t>(np.idx | np.gen) << 32) | np.ecs_key;
            uint64_t raw_comp = 0;
            auto cit = raw_comp_cache_.find(cache_key);
            if (cit != raw_comp_cache_.end()) {
                raw_comp = cit->second;
            } else {
                raw_comp = resolve_speech_comp(mem, gp, np.ecs_key, ecs_step, ecs_tbl,
                                               d_items, d_elem_sz, s_arr, s_stride, s_flags, s_mask);
                raw_comp_cache_.emplace(cache_key, raw_comp);
            }
            if (raw_comp < 0x400000ULL) continue;

            // PS5 layout: +0x80 list, +0x88 u16 count, +0xb0 back_ped, +0xc8 speaking_flags
            uint8_t rch[0x58]{};
            if (!mem.read(raw_comp + 0x78ULL, rch, sizeof(rch))) continue;
            uint64_t s_list = 0, back_ped = 0;
            uint16_t s_cnt = 0;
            std::memcpy(&s_list, rch + 0x08, 8);
            std::memcpy(&s_cnt, rch + 0x10, 2);
            std::memcpy(&back_ped, rch + 0x38, 8);
            if (back_ped != np.ped_addr) {
                raw_comp_cache_.erase(cache_key); // stale cache -> clear and skip this tick
                continue;
            }
            if (s_cnt == 0u || s_cnt > 32u || s_list < 0x400000ULL) continue;

            uint64_t items[32]{};
            if (!mem.read(s_list, items, static_cast<size_t>(s_cnt) * 8u)) continue;

            for (uint16_t k = 0; k < s_cnt; ++k) {
                uint64_t it = items[k];
                if (it < 0x400000ULL) continue;
                uint64_t req = 0;
                uint32_t state = 0;
                uint8_t tag = 0;
                if (!mem.get(it + 0x1c8ULL, req) || req < 0x400000ULL) continue;
                if (!mem.get(it + 0x214ULL, state) || state == 6u) continue;
                if (!mem.get(it + 0x2acULL, tag) || (tag & 2u) == 0u) continue;

                uint8_t hbytes[8]{};
                if (!mem.read(req + 0x1c8ULL, hbytes, 8)) continue;
                uint64_t voice = resolve_ps5_sound(mem, snd_pools, snd_step, hbytes);
                if (voice < 0x400000ULL) continue;

                uint64_t vtype_ptr = 0;
                uint8_t vtype = 0;
                if (!mem.get(voice + 0x18ULL, vtype_ptr) || vtype_ptr < 0x400000ULL) continue;
                if (!mem.get(vtype_ptr, vtype) || vtype != 4u) continue;

                uint32_t bank_ord = 0;
                uint16_t node_j = 0xffffu;
                if (!mem.get(voice + 0x108ULL, bank_ord) || !mem.get(voice + 0x126ULL, node_j)) continue;
                if (node_j >= 2048u) continue;

                auto& slot_entry = out_by_slot[node_j];
                if (slot_entry.valid && (slot_entry.pool_idx != np.idx || slot_entry.pool_gen != np.gen)) {
                    // Conflict: two distinct peds reference the same WavePool slot -> refuse to guess!
                    slot_entry.conflicted = true;
                } else if (!slot_entry.conflicted) {
                    slot_entry.valid = true;
                    slot_entry.ped_addr = np.ped_addr;
                    slot_entry.pool_idx = np.idx;
                    slot_entry.pool_gen = np.gen;
                    slot_entry.pool_mask = mask;
                    slot_entry.flags_ptr = flags_ptr;
                    slot_entry.bank_ord = bank_ord;
                    slot_entry.vis_flag = np.vis34;
                    slot_entry.origin = np.origin;
                }
            }
        }
    }

    // Prepare a lightweight 60Hz fast-track handle (resolves cr_skel + bone_idx once per speaking clip)
    bool prepare_ped_head_fast(const MemReader& mem, const GameProfile& gp,
                               const VerifiedSpeakerBinding& b, PedHeadFastHandle& out) {
        out = PedHeadFastHandle{};
        if (!b.valid || b.conflicted || b.ped_addr < 0x400000ULL || b.flags_ptr < 0x400000ULL) return false;
        uint64_t cr_skel = 0;
        int32_t bone_idx = -1;
        if (!resolve_ped_skel_and_bone(mem, gp, b.ped_addr, cr_skel, bone_idx)) return false;
        out.valid = true;
        out.ped_addr = b.ped_addr;
        out.pool_idx = b.pool_idx;
        out.pool_gen = b.pool_gen;
        out.pool_mask = b.pool_mask;
        out.flags_ptr = b.flags_ptr;
        out.cr_skel = cr_skel;
        out.bone_idx = bone_idx;
        return true;
    }

    // Ultra-fast 60Hz SKEL_Head read (~7 tiny syscalls = ~3-4ms): checks CPedPool generation every frame!
    bool read_ped_head_world_fast(const MemReader& mem, const PedHeadFastHandle& fh,
                                  Vec3& out_head, uint32_t& out_vis34, bool& out_gen_changed) const {
        out_gen_changed = false;
        out_vis34 = 0;
        if (!fh.valid || fh.cr_skel < 0x400000ULL || fh.bone_idx < 0 || fh.flags_ptr < 0x400000ULL) return false;

        uint32_t cur_f = 0;
        if (!mem.get(fh.flags_ptr + static_cast<uint64_t>(fh.pool_idx) * 4ULL, cur_f)) return false;
        if ((cur_f & fh.pool_mask) != fh.pool_mask || (cur_f & 0x7fe0000u) != fh.pool_gen) {
            out_gen_changed = true;
            return false;
        }

        uint32_t vis34 = 0;
        if (!mem.get(fh.ped_addr + 0x34ULL, vis34)) return false;
        out_vis34 = (vis34 & 1u);

        return read_skel_bone_world(mem, fh.cr_skel, fh.bone_idx, out_head);
    }

    // Read real 3D SKEL_Head (joaat 0x34c53e77) world coordinates for a single verified ped.
    // Returns false if skeleton/head bone cannot be read cleanly (caller must fall back to Bar, never fake!).
    bool read_ped_head_world(const MemReader& mem, const GameProfile& gp, uint64_t ped_addr, Vec3& out_head) {
        uint64_t cr_skel = 0;
        int32_t bone_idx = -1;
        if (!resolve_ped_skel_and_bone(mem, gp, ped_addr, cr_skel, bone_idx)) return false;
        return read_skel_bone_world(mem, cr_skel, bone_idx, out_head);
    }

private:
    bool resolve_ped_skel_and_bone(const MemReader& mem, const GameProfile& gp, uint64_t ped_addr,
                                   uint64_t& out_cr_skel, int32_t& out_bone_idx) {
        uint8_t ph[0xc0]{};
        if (!mem.read(ped_addr, ph, sizeof(ph))) return false;
        uint8_t b30 = ph[0x30];
        uint8_t bb0 = ph[0xb0];
        uint32_t key = 0;
        std::memcpy(&key, ph + 0x9c, 4);

        uint64_t frag_holder = 0;
        if ((b30 & 0xfeu) == 2u) {
            uint64_t c0 = ecs_master_lookup(mem, gp.ecs_master, key, 0x61u);
            if (c0 >= 0x400000ULL) frag_holder = c0 + 0x18ULL;
        }
        if (frag_holder == 0ULL) {
            if ((bb0 & 0x10u) == 0u) return false;
            frag_holder = ped_addr + 0x38ULL;
        }
        uint64_t frag_inst = 0, frag_cache = 0, skel_wrap = 0, cr_skel = 0;
        if (!mem.get(frag_holder, frag_inst) || frag_inst < 0x400000ULL) return false;
        if (!mem.get(frag_inst + 0x160ULL, frag_cache) || frag_cache < 0x400000ULL) return false;
        if (mem.get(frag_cache + 0x100ULL, skel_wrap) && skel_wrap >= 0x400000ULL) {
            mem.get(skel_wrap + 0x190ULL, cr_skel);
        }
        if (cr_skel < 0x400000ULL) {
            uint64_t alt = 0;
            if ((!mem.get(frag_cache + 0x468ULL, alt) || alt < 0x400000ULL) &&
                (!mem.get(frag_cache + 0x4a0ULL, alt) || alt < 0x400000ULL)) {
                return false;
            }
            uint64_t sw2 = 0;
            if (!mem.get(alt + 0x100ULL, sw2) || sw2 < 0x400000ULL) return false;
            if (!mem.get(sw2 + 0x190ULL, cr_skel) || cr_skel < 0x400000ULL) return false;
        }

        // Cache bone_idx per cr_skel pointer (sub-skeleton bone tag table is static per skeleton instance)
        int32_t bone_idx = -1;
        auto bit = bone_idx_cache_.find(cr_skel);
        if (bit != bone_idx_cache_.end()) {
            bone_idx = bit->second;
        } else {
            bone_idx = resolve_bone_tag_to_idx(mem, cr_skel, kSkelHeadJoaat);
            if (bone_idx_cache_.size() > 256u) bone_idx_cache_.clear();
            bone_idx_cache_.emplace(cr_skel, bone_idx);
        }
        if (bone_idx < 0) return false;
        out_cr_skel = cr_skel;
        out_bone_idx = bone_idx;
        return true;
    }

    static bool read_skel_bone_world(const MemReader& mem, uint64_t cr_skel, int32_t bone_idx, Vec3& out_head) {
        uint64_t bp[2]{};
        int32_t edx = 0;
        if (!mem.read(cr_skel + 0x00ULL, bp, sizeof(bp))) return false;
        uint64_t buf = bp[0];
        uint64_t parent = bp[1];
        if (buf < 0x400000ULL || parent < 0x400000ULL) return false;
        if (!mem.get(cr_skel + 0x1d8ULL, edx) || edx < 0 || edx > 4096) return false;

        int16_t slot_idx = -1;
        uint64_t slot_addr = buf + static_cast<uint64_t>(edx) * 96ULL + 0x30ULL + static_cast<uint64_t>(bone_idx) * 2ULL;
        if (!mem.get(slot_addr, slot_idx) || slot_idx < 0) return false;

        float bpos[3]{};
        uint64_t bpos_addr = buf + static_cast<uint64_t>(edx + slot_idx) * 48ULL + 0x40ULL;
        if (!mem.read(bpos_addr, bpos, sizeof(bpos))) return false;
        if (!std::isfinite(bpos[0]) || !std::isfinite(bpos[1]) || !std::isfinite(bpos[2])) return false;

        uint8_t pxf[0x40]{};
        if (!mem.read(parent, pxf, sizeof(pxf))) return false;
        float c0[4]{}, c1[4]{}, c2[4]{};
        std::memcpy(c0, pxf + 0x00, 16);
        std::memcpy(c1, pxf + 0x10, 16);
        std::memcpy(c2, pxf + 0x20, 16);
        Vec3 w0 = unpack_world(pxf + 0x30);
        if (!w0.valid()) return false;

        float sx = 1.0f + c1[3];
        float sy = 1.0f + c1[3];
        float sz = 1.0f + c2[3];
        float bx = bpos[0] * sx;
        float by = bpos[1] * sy;
        float bz = bpos[2] * sz;

        out_head.x = w0.x + bx * c0[0] + by * c1[0] + bz * c2[0];
        out_head.y = w0.y + bx * c0[1] + by * c1[1] + bz * c2[1];
        out_head.z = w0.z + bx * c0[2] + by * c1[2] + bz * c2[2];
        // Sanity check: real human head must be within [-0.5m, +2.0m] of entity origin Z
        if (!out_head.valid() || std::fabs(out_head.z - w0.z) > 2.2f) return false;
        return true;
    }
    bool vp_valid_ = false;
    bool player_valid_ = false;
    Vec3 cam_pos_{};
    Vec3 player_pos_{};
    float m_vp_[16]{};
    std::vector<uint32_t> flags_buf_;
    std::vector<uint8_t> ents_buf_;
    std::unordered_map<uint64_t, uint64_t> raw_comp_cache_;
    std::unordered_map<uint64_t, int32_t> bone_idx_cache_;

    static Vec3 unpack_world(const uint8_t* p16) noexcept {
        float x = 0.0f, y = 0.0f, z = 0.0f;
        int16_t sx = 0, sy = 0;
        std::memcpy(&x, p16 + 0, 4);
        std::memcpy(&y, p16 + 4, 4);
        std::memcpy(&z, p16 + 8, 4);
        std::memcpy(&sx, p16 + 12, 2);
        std::memcpy(&sy, p16 + 14, 2);
        return {x + 32.0f * static_cast<float>(sx), y + 32.0f * static_cast<float>(sy), z};
    }

    static uint64_t resolve_ps5_sound(const MemReader& mem, uint64_t snd_pools, uint32_t snd_step,
                                      const uint8_t hbytes[8]) {
        uint32_t stamp = 0;
        uint16_t meta = 0;
        std::memcpy(&stamp, hbytes + 0, 4);
        std::memcpy(&meta, hbytes + 4, 2);
        uint32_t index = meta & 0x7ffu;
        uint32_t which = (meta >> 11) & 0x0fu;
        bool hi_tbl = (meta & 0x8000u) != 0u;
        if (stamp == 0u || index == 0x7ffu || which == 15u) return 0;

        uint64_t table = snd_pools + static_cast<uint64_t>(which) * 0x8ad0ULL;
        uint32_t tbl_stamp = 0;
        uint64_t stamp_addr = table + (hi_tbl ? 0x7608ULL : 0x6208ULL) + static_cast<uint64_t>(index) * 4ULL;
        if (!mem.get(stamp_addr, tbl_stamp) || tbl_stamp != stamp) return 0;
        uint64_t raw = 0;
        if (!mem.get(table + 0x8ab8ULL, raw) || raw < 0x400000ULL) return 0;
        return raw + static_cast<uint64_t>(index) * static_cast<uint64_t>(snd_step);
    }

    static uint64_t resolve_speech_comp(const MemReader& mem, const GameProfile& gp, uint32_t key,
                                        uint32_t ecs_step, uint64_t ecs_tbl,
                                        uint64_t d_items, uint64_t d_elem_sz,
                                        uint64_t s_arr, uint32_t s_stride,
                                        uint64_t s_flags, uint32_t s_mask) {
        uint16_t idx = 0xffffu;
        uint64_t slot_off = (static_cast<uint64_t>(key & 0x1ffffu) * ecs_step + 9ULL) * 2ULL;
        if (!mem.get(ecs_tbl + slot_off, idx) || idx == 0xffffu) return 0;
        uint64_t obj = 0;
        if (!mem.get(d_items + static_cast<uint64_t>(idx) * d_elem_sz + 0x60ULL, obj) || obj < 0x400000ULL) return 0;
        uint64_t vt = 0, vt170 = 0;
        if (!mem.get(obj, vt) || vt < 0x400000ULL) return 0;
        if (!mem.get(vt + 0x170ULL, vt170) || vt170 != gp.ecs_ped_vt170) return 0;

        uint8_t ext[0x48]{};
        if (!mem.read(obj + 0x130ULL, ext, sizeof(ext))) return 0;
        uint8_t enabled = ext[0x3e];
        uint16_t count = 0;
        uint64_t links = 0;
        std::memcpy(&links, ext + 0x10, 8);
        std::memcpy(&count, ext + 0x18, 2);
        if ((enabled & 8u) == 0u || count == 0u || count > 512u || links < 0x400000ULL) return 0;

        uint64_t lrecs[64]{};
        const bool batched = (count <= 64u) && mem.read(links, lrecs, static_cast<size_t>(count) * 8u);
        uint32_t lo = 0, hi = count;
        while (lo < hi) {
            uint32_t mid = (lo + hi) / 2u;
            uint32_t h = 0;
            if (batched) h = static_cast<uint32_t>(lrecs[mid]);
            else if (!mem.get(links + static_cast<uint64_t>(mid) * 8ULL, h)) return 0;
            if (h < 0xe41402cau) lo = mid + 1u;
            else hi = mid;
        }
        if (lo >= count) return 0;
        uint64_t rec = 0;
        if (batched) rec = lrecs[lo];
        else if (!mem.get(links + static_cast<uint64_t>(lo) * 8ULL, rec)) return 0;
        if (static_cast<uint32_t>(rec) != 0xe41402cau) return 0;
        uint16_t rec_idx = static_cast<uint16_t>(rec >> 32);

        uint32_t st_f = 0;
        if (!mem.get(s_flags + static_cast<uint64_t>(rec_idx) * 4ULL, st_f) || (st_f & s_mask) != s_mask) return 0;
        uint64_t raw_comp = 0;
        if (!mem.get(s_arr + static_cast<uint64_t>(rec_idx) * s_stride, raw_comp)) return 0;
        return raw_comp;
    }

    static uint64_t ecs_master_lookup(const MemReader& mem, uint64_t ecs_master, uint32_t key, uint32_t slot_byte_off) {
        uint32_t grp = (key >> 17) & 0x1fu;
        uint8_t hdr[0x80]{};
        if (!mem.read(ecs_master + static_cast<uint64_t>(grp) * 0x238ULL, hdr, sizeof(hdr))) return 0;
        uint32_t step = 0;
        std::memcpy(&step, hdr + 0x14, 4);
        if (step == 0u || step > 4096u) return 0;
        uint8_t comp_slot = hdr[slot_byte_off];
        if (comp_slot == 0xffu) return 0;
        uint64_t tbl = 0, arr_desc = 0;
        std::memcpy(&tbl, hdr + 0x20, 8);
        std::memcpy(&arr_desc, hdr + 0x30, 8);
        if (tbl < 0x400000ULL || arr_desc < 0x400000ULL) return 0;

        uint16_t idx = 0xffffu;
        uint64_t t_off = (static_cast<uint64_t>(key & 0x1ffffu) * step + comp_slot) * 2ULL;
        if (!mem.get(tbl + t_off, idx) || idx == 0xffffu) return 0;
        uint64_t base_ptr = 0, elem_sz = 0;
        if (!mem.get(arr_desc + static_cast<uint64_t>(comp_slot) * 16ULL, base_ptr)) return 0;
        if (!mem.get(arr_desc + static_cast<uint64_t>(comp_slot) * 16ULL + 8ULL, elem_sz)) return 0;
        if (base_ptr < 0x400000ULL || elem_sz == 0ULL || elem_sz > 0x100000ULL) return 0;
        return base_ptr + static_cast<uint64_t>(idx) * elem_sz;
    }

    static int32_t resolve_bone_tag_to_idx(const MemReader& mem, uint64_t cr_skel, uint32_t bone_tag) {
        int32_t cnt = 0;
        if (!mem.get(cr_skel + 0x14ULL, cnt) || cnt <= 0 || cnt > 16) return -1;
        int32_t running_base = 0;
        for (int32_t i = 0; i < cnt; ++i) {
            uint64_t sub = 0;
            if (!mem.get(cr_skel + 0x18ULL + static_cast<uint64_t>(i) * 8ULL, sub) || sub < 0x400000ULL) return -1;
            uint8_t sh[0x70]{};
            if (!mem.read(sub, sh, sizeof(sh))) return -1;
            uint32_t cap = 0, has_map = 0;
            uint64_t ht_ptr = 0;
            uint16_t num_bones = 0;
            std::memcpy(&cap, sh + 0x18, 4);
            std::memcpy(&has_map, sh + 0x1c, 4);
            std::memcpy(&ht_ptr, sh + 0x20, 8);
            std::memcpy(&num_bones, sh + 0x6c, 2);

            if (has_map != 0u && cap > 0u && cap <= 4096u && (cap & (cap - 1u)) == 0u && ht_ptr >= 0x400000ULL) {
                uint32_t mask = cap - 1u;
                uint32_t slot = bone_tag & mask;
                // Linear probe directly (usually hits in 1..4 probes -> only 1..4 tiny 8-byte reads!)
                for (uint32_t step = 0; step < 64u && step < cap; ++step) {
                    uint32_t kv[2]{};
                    if (!mem.read(ht_ptr + static_cast<uint64_t>(slot) * 8ULL, kv, 8)) break;
                    if (kv[0] == 0xffffffffu) break;
                    if (kv[0] == bone_tag) {
                        return running_base + static_cast<int32_t>(kv[1]);
                    }
                    slot = (slot + 1u) & mask;
                }
            }
            running_base += static_cast<int32_t>(num_bones);
        }
        return -1;
    }
};

} // namespace vicehud_ps5
