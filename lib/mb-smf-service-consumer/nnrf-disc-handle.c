/*
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2025 British Broadcasting Corporation
 * Author(s): David Waring <david.waring2@bbc.co.uk>
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */

#include "ogs-sbi.h"

#include "mbs-area-select.h"
#include "nnrf-disc-handle.h"

/* Whether the NF instance of an MB-SMF serves the TAI: the TAIs of its MbSmfInfo entries together make its MB-SMF service area, and one that
 * registered no area is not held to one. */
static bool _mbs_area_instance_serves(const void *instance, const ogs_5gs_tai_t *tai)
{
    const ogs_sbi_nf_instance_t *nf_instance = instance;
    ogs_sbi_nf_info_t *nf_info;
    bool has_info = false;

    ogs_list_for_each(&nf_instance->nf_info_list, nf_info) {
        if (nf_info->nf_type != OpenAPI_nf_type_MB_SMF) continue;
        has_info = true;
        if (ogs_sbi_check_smf_info_tai(&nf_info->mb_smf.served, (ogs_5gs_tai_t *)tai)) return true;
    }

    /* An MB-SMF that registered no MbSmfInfo is not held to an area. */
    return !has_info;
}

/* The MB-SMF that the NRF returned for an MBS service area: the one whose MB-SMF service area covers the whole area, among those that also
 * match the other parameters of the discovery. *outcome says why none is, when none is.
 * Basis: 3GPP TS 23.247 V19.3.0, clause 7.1.1.2. */
static ogs_sbi_nf_instance_t *__find_covering_instance(OpenAPI_search_result_t *search_result, OpenAPI_nf_type_e target_nf_type,
                                                       OpenAPI_nf_type_e requester_nf_type,
                                                       ogs_sbi_discovery_option_t *discovery_option,
                                                       const mb_smf_sc_mbs_service_area_t *area, _mbs_area_select_e *outcome,
                                                       mb_smf_sc_mbs_service_area_groups_t **groups)
{
    ogs_5gs_tai_t *tais = NULL;
    size_t num_tais = _mbs_service_area_collect_tais(area, &tais);
    const void **candidates = NULL;
    size_t num_candidates = 0, chosen = 0;
    ogs_sbi_nf_instance_t *found = NULL;
    OpenAPI_lnode_t *node;

    if (search_result->nf_instances) {
        candidates = ogs_calloc(search_result->nf_instances->count ? search_result->nf_instances->count : 1, sizeof(*candidates));
        OpenAPI_list_for_each(search_result->nf_instances, node) {
            OpenAPI_nf_profile_t *profile = node->data;
            ogs_sbi_nf_instance_t *nf_instance;
            if (!profile || !profile->nf_instance_id) continue;
            nf_instance = ogs_sbi_nf_instance_find(profile->nf_instance_id);
            if (!nf_instance || nf_instance->nf_type != target_nf_type) continue;
            /* every other parameter of the discovery holds for it: the choice is among the MB-SMFs that could be sent the request */
            if (!ogs_sbi_discovery_param_is_matched(nf_instance, target_nf_type, requester_nf_type, discovery_option)) continue;
            candidates[num_candidates++] = nf_instance;
        }
    }

    /* what an earlier refusal left is out of date */
    if (groups) {
        _mbs_area_groups_free(*groups);
        *groups = NULL;
    }

    *outcome = _mbs_area_select(tais, num_tais, candidates, num_candidates, _mbs_area_instance_serves, &chosen);
    if (*outcome == MBS_AREA_SELECT_ONE) {
        found = (ogs_sbi_nf_instance_t *)candidates[chosen];
    } else if (*outcome == MBS_AREA_SELECT_TOO_LARGE && groups && num_tais) {
        /* The consumer is told the groups of the area that one MB-SMF serves each.
           Basis: 3GPP TS 23.247 V19.3.0, clause 7.1.1.2. */
        size_t *group_of = ogs_calloc(num_tais, sizeof(*group_of));
        if (group_of) {
            size_t num_groups = _mbs_area_group_tais(tais, num_tais, candidates, num_candidates, _mbs_area_instance_serves, group_of);
            *groups = _mbs_area_groups_build(area, tais, num_tais, group_of, num_groups);
            ogs_free(group_of);
        }
    }

    if (candidates) ogs_free(candidates);
    if (tais) ogs_free(tais);
    return found;
}

static int __handle(ogs_sbi_xact_t *xact, ogs_sbi_message_t *message, ogs_sbi_response_t *response,
                    const mb_smf_sc_mbs_service_area_t *area, _mbs_area_select_e *outcome,
                    mb_smf_sc_mbs_service_area_groups_t **groups)
{
    int ret = OGS_ERROR;
    ogs_debug("NRF Discovery response for MB-SMF API");
    SWITCH(message->h.resource.component[0])
    CASE(OGS_SBI_RESOURCE_NAME_NF_INSTANCES)
        ogs_debug("NRF NF Instance API");
        SWITCH(message->h.method)
        CASE(OGS_SBI_HTTP_METHOD_GET)
            ogs_debug("NRF NF Instance GET response");
            OpenAPI_search_result_t *SearchResult = message->SearchResult;
            if (!SearchResult) {
                char *method = response->h.method;
                ogs_sbi_message_free(message);
                response->h.method = NULL;
                ogs_sbi_header_free(&response->h);
                response->h.method = method;
                ogs_sbi_parse_response(message, response);
                SearchResult = message->SearchResult;
            }
            if (!SearchResult) {
                ogs_error("No SearchResult");
                break;
            }
            ogs_sbi_object_t *object = xact->sbi_object;
            OpenAPI_nf_type_e target_nf_type = ogs_sbi_service_name_to_nf_type(xact->service_name);
            OpenAPI_nf_type_e requester_nf_type = xact->requester_nf_type;
            ogs_sbi_discovery_option_t *discovery_option = xact->discovery_option;
            ogs_nnrf_disc_handle_nf_discover_search_result(SearchResult);
            ogs_sbi_nf_instance_t *nf_instance = NULL;
            if (area && outcome) {
                nf_instance = __find_covering_instance(SearchResult, target_nf_type, requester_nf_type, discovery_option, area, outcome, groups);
                if (!nf_instance) {
                    ogs_error("(NF discover) No MB-SMF whose service area covers the MBS service area [%s]",
                              _mbs_area_select_cause(*outcome) ? _mbs_area_select_cause(*outcome) : "none");
                    break;
                }
            } else {
                nf_instance = ogs_sbi_nf_instance_find_by_discovery_param(target_nf_type, requester_nf_type, discovery_option);
            }
            if (!nf_instance) {
                ogs_error("(NF discover) No [%s:%s]", OpenAPI_service_name_ToString(xact->service_name),
                          OpenAPI_nf_type_ToString(requester_nf_type));
                break;
            }
            OGS_SBI_SETUP_NF_INSTANCE(object->service_name_array[xact->service_name], nf_instance);
            ogs_debug("Sending transaction to MB-SMF instance");
            ogs_expect(true == ogs_sbi_send_request_to_nf_instance(nf_instance, xact));
            ret = OGS_OK;
            break;
        DEFAULT
            break;
        END
    DEFAULT
        break;
    END

    return ret;
}

int _nnrf_disc_handle(ogs_sbi_xact_t *xact, ogs_sbi_message_t *message, ogs_sbi_response_t *response)
{
    return __handle(xact, message, response, NULL, NULL, NULL);
}

int _nnrf_disc_handle_for_area(ogs_sbi_xact_t *xact, ogs_sbi_message_t *message, ogs_sbi_response_t *response,
                               const mb_smf_sc_mbs_service_area_t *area, _mbs_area_select_e *outcome,
                               mb_smf_sc_mbs_service_area_groups_t **groups)
{
    return __handle(xact, message, response, area, outcome, groups);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
