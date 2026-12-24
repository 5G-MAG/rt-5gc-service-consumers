/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#include <stdint.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "ncgi-tai.h"
#include "tai.h"
#include "priv_mbs-service-area.h"
#include "priv_ncgi-tai.h"
#include "priv_tai.h"

#include "mbs-area-select.h"

static void __to_ogs_tai(ogs_5gs_tai_t *dst, const mb_smf_sc_tai_t *src)
{
    memset(dst, 0, sizeof(*dst));
    dst->plmn_id = src->plmn_id;
    dst->tac.v = src->tac;
}

static bool __tai_equal(const ogs_5gs_tai_t *a, const ogs_5gs_tai_t *b)
{
    return memcmp(&a->plmn_id, &b->plmn_id, OGS_PLMN_ID_LEN) == 0 && a->tac.v == b->tac.v;
}

static size_t __add_tai(ogs_5gs_tai_t **tais, size_t *num, size_t *cap, const mb_smf_sc_tai_t *tai)
{
    ogs_5gs_tai_t one;
    size_t i;

    __to_ogs_tai(&one, tai);
    for (i = 0; i < *num; i++) {
        if (__tai_equal(&(*tais)[i], &one)) return *num;
    }
    if (*num == *cap) {
        size_t new_cap = *cap ? *cap * 2 : 16;
        ogs_5gs_tai_t *grown = ogs_realloc(*tais, new_cap * sizeof(**tais));
        if (!grown) return *num;
        *tais = grown;
        *cap = new_cap;
    }
    (*tais)[(*num)++] = one;
    return *num;
}

size_t _mbs_service_area_collect_tais(const mb_smf_sc_mbs_service_area_t *area, ogs_5gs_tai_t **tais)
{
    size_t num = 0, cap = 0;
    mb_smf_sc_tai_t *tai;
    mb_smf_sc_ncgi_tai_t *ncgi_tai;

    *tais = NULL;
    if (!area) return 0;

    ogs_list_for_each(&area->tais, tai) {
        __add_tai(tais, &num, &cap, tai);
    }
    ogs_list_for_each(&area->ncgi_tais, ncgi_tai) {
        __add_tai(tais, &num, &cap, &ncgi_tai->tai);
    }
    return num;
}

_mbs_area_select_e _mbs_area_select(const ogs_5gs_tai_t *tais, size_t num_tais, const void *const *candidates, size_t num_candidates,
                                    _mbs_area_serves_f serves, size_t *chosen)
{
    size_t c, t;
    bool all_served_somewhere = true;

    /* Basis: 3GPP TS 23.247 V19.3.0, clause 7.1.1.2. */
    if (num_candidates == 0) return MBS_AREA_SELECT_NOT_SUPPORTED;

    for (c = 0; c < num_candidates; c++) {
        bool covers = true;
        for (t = 0; t < num_tais; t++) {
            if (!serves(candidates[c], &tais[t])) {
                covers = false;
                break;
            }
        }
        if (covers) {
            if (chosen) *chosen = c;
            return MBS_AREA_SELECT_ONE;
        }
    }

    for (t = 0; t < num_tais && all_served_somewhere; t++) {
        bool served_by_one = false;
        for (c = 0; c < num_candidates; c++) {
            if (serves(candidates[c], &tais[t])) {
                served_by_one = true;
                break;
            }
        }
        if (!served_by_one) all_served_somewhere = false;
    }

    return all_served_somewhere ? MBS_AREA_SELECT_TOO_LARGE : MBS_AREA_SELECT_NOT_SUPPORTED;
}

size_t _mbs_area_group_tais(const ogs_5gs_tai_t *tais, size_t num_tais, const void *const *candidates, size_t num_candidates,
                            _mbs_area_serves_f serves, size_t *group_of)
{
    size_t t, c, groups = 0, assigned = 0;

    for (t = 0; t < num_tais; t++) group_of[t] = SIZE_MAX;

    /* Basis: 3GPP TS 23.247 V19.3.0, clause 7.1.1.2. */
    while (assigned < num_tais) {
        size_t best = 0, best_count = 0;

        for (c = 0; c < num_candidates; c++) {
            size_t count = 0;
            for (t = 0; t < num_tais; t++) {
                if (group_of[t] == SIZE_MAX && serves(candidates[c], &tais[t])) count++;
            }
            if (count > best_count) {
                best = c;
                best_count = count;
            }
        }
        if (best_count == 0) break;

        for (t = 0; t < num_tais; t++) {
            if (group_of[t] == SIZE_MAX && serves(candidates[best], &tais[t])) group_of[t] = groups;
        }
        assigned += best_count;
        groups++;
    }

    return groups;
}

static size_t __group_of_tai(const mb_smf_sc_tai_t *tai, const ogs_5gs_tai_t *tais, size_t num_tais, const size_t *group_of)
{
    ogs_5gs_tai_t one;
    size_t i;

    __to_ogs_tai(&one, tai);
    for (i = 0; i < num_tais; i++) {
        if (__tai_equal(&tais[i], &one)) return group_of[i];
    }
    return SIZE_MAX;
}

mb_smf_sc_mbs_service_area_groups_t *_mbs_area_groups_build(const mb_smf_sc_mbs_service_area_t *area, const ogs_5gs_tai_t *tais, size_t num_tais,
                                                            const size_t *group_of, size_t num_groups)
{
    mb_smf_sc_mbs_service_area_groups_t *groups;
    mb_smf_sc_tai_t *tai;
    mb_smf_sc_ncgi_tai_t *ncgi_tai;
    mb_smf_sc_intended_service_area_t *isa;
    size_t g;

    if (!area || num_groups == 0) return NULL;

    groups = ogs_calloc(1, sizeof(*groups));
    if (!groups) return NULL;
    groups->areas = ogs_calloc(num_groups, sizeof(*groups->areas));
    if (!groups->areas) {
        ogs_free(groups);
        return NULL;
    }
    groups->count = num_groups;
    for (g = 0; g < num_groups; g++) groups->areas[g] = _mbs_service_area_new();

    ogs_list_for_each(&area->tais, tai) {
        size_t g_of = __group_of_tai(tai, tais, num_tais, group_of);
        mb_smf_sc_tai_t *copy = NULL;
        if (g_of >= num_groups) continue;
        _tai_copy(&copy, tai);
        ogs_list_add(&groups->areas[g_of]->tais, copy);
    }
    ogs_list_for_each(&area->ncgi_tais, ncgi_tai) {
        size_t g_of = __group_of_tai(&ncgi_tai->tai, tais, num_tais, group_of);
        mb_smf_sc_ncgi_tai_t *copy = NULL;
        if (g_of >= num_groups) continue;
        _ncgi_tai_copy(&copy, ncgi_tai);
        ogs_list_add(&groups->areas[g_of]->ncgi_tais, copy);
    }
    /* The intended service areas of NR NTN only restrict the union, so every group keeps them. */
    ogs_list_for_each(&area->intended_service_areas, isa) {
        for (g = 0; g < num_groups; g++) {
            mb_smf_sc_mbs_service_area_add_intended_service_area(groups->areas[g], isa->coordinates, isa->coordinates_len);
        }
    }

    return groups;
}

void _mbs_area_groups_free(mb_smf_sc_mbs_service_area_groups_t *groups)
{
    size_t g;

    if (!groups) return;
    for (g = 0; g < groups->count; g++) _mbs_service_area_free(groups->areas[g]);
    if (groups->areas) ogs_free(groups->areas);
    ogs_free(groups);
}

bool _mbs_area_prepare_discovery(ogs_sbi_discovery_option_t *option, const ogs_5gs_tai_t *tais, size_t num_tais)
{
    bool delegated;

    if (!option || num_tais == 0) return false;

    switch (ogs_sbi_self()->client_delegated_config.nrf.disc) {
    case OGS_SBI_CLIENT_DELEGATED_YES:
        delegated = true;
        break;
    case OGS_SBI_CLIENT_DELEGATED_AUTO:
        delegated = (NF_INSTANCE_CLIENT(ogs_sbi_self()->scp_instance) != NULL);
        break;
    default:
        delegated = false;
        break;
    }

    if (ogs_sbi_self()->nrf_instance && !delegated) return true;

    ogs_sbi_discovery_option_set_tai(option, (ogs_5gs_tai_t *)&tais[0]);
    return false;
}

const mb_smf_sc_mbs_service_area_t *_mbs_area_for_selection(const ogs_sbi_xact_t *xact, const mb_smf_sc_mbs_service_area_t *area)
{
    const char *method;

    if (!xact || !area || !xact->request) return NULL;
    if (ogs_list_count(&area->tais) + ogs_list_count(&area->ncgi_tais) == 0) return NULL;
    if (xact->discovery_option && xact->discovery_option->tai_presence) return NULL;

    method = xact->request->h.method;
    if (!method || strcmp(method, OGS_SBI_HTTP_METHOD_POST)) return NULL;
    if (xact->request->h.resource.component[1]) return NULL;

    return area;
}

OpenAPI_problem_details_t *_mbs_area_refusal(_mbs_area_select_e outcome)
{
    const char *cause = _mbs_area_select_cause(outcome);
    OpenAPI_problem_details_t *problem;

    if (!cause) return NULL;

    problem = ogs_calloc(1, sizeof(*problem));
    if (!problem) return NULL;
    problem->is_status = true;
    problem->status = OGS_SBI_HTTP_STATUS_FORBIDDEN;
    problem->title = ogs_strdup("MBS service area refused");
    problem->detail = ogs_strdup(outcome == MBS_AREA_SELECT_TOO_LARGE
            ? "The MBS service area cannot be covered by the MB-SMF service area of a single MB-SMF"
            : "The MBS service area is not supported: a TAI of it is served by no MB-SMF");
    problem->cause = ogs_strdup(cause);
    return problem;
}

const char *_mbs_area_select_cause(_mbs_area_select_e outcome)
{
    switch (outcome) {
    case MBS_AREA_SELECT_TOO_LARGE: return "MBS_SERVICE_AREA_TOO_LARGE";
    case MBS_AREA_SELECT_NOT_SUPPORTED: return "MBS_SERVICE_AREA_NOT_SUPPORTED";
    default: break;
    }
    return NULL;
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
