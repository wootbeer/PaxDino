// The PAL ROM's function tables (RecompiledFuncsPal/recomp_overlays.inl, from
// turokrw.pal.toml; docs/PAL.md), registered when the PAL game starts
// (its GameEntry's before_init_callback). The same as register_overlays.cpp
// for the US ROM; a file of its own since both .inl files define the same
// static tables.
#ifdef TRW_HAS_PAL

#include "librecomp/overlays.hpp"

#define recomp_entrypoint recomp_entrypoint_pal
#include "../../RecompiledFuncsPal/recomp_overlays.inl"
#undef recomp_entrypoint

void trw_install_crash_handler(const SectionTableEntry* sections, size_t num_sections);

void register_trw_overlays_pal() {
    recomp::overlays::overlay_section_table_data_t sections{
        .code_sections = section_table,
        .num_code_sections = ARRLEN(section_table),
        .total_num_sections = num_sections,
    };

    recomp::overlays::overlays_by_index_t overlays{
        .table = overlay_sections_by_index,
        .len = ARRLEN(overlay_sections_by_index),
    };

    recomp::overlays::register_overlays(sections, overlays);
    trw_install_crash_handler(section_table, ARRLEN(section_table));
}

#endif
