/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The choice of the MB-SMF for an MBS service area, on the library sources as they are: the MB-SMF has to cover the whole
 * MBS service area with its MB-SMF service area, and an area that no single MB-SMF covers is refused.
 * Basis: 3GPP TS 23.247 V19.3.0, clause 7.1.1.2.
 * Baseline: TS 23.247 V19.3.0, TS 29.510 V19.8.0
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "context.h"
#include "mbs-service-area.h"
#include "ncgi-tai.h"
#include "tai.h"
#include "mbs-area-select.h"
#include "priv_mbs-session.h"
#include "priv_mbs-service-area.h"
#include "priv_tmgi.h"

#include "real-session-seams.h"

#include "unit-test.h"

/* The MB-SMF service area of a candidate: the TACs of PLMN 001-01 that it serves, none for an MB-SMF that registered no area. */
static ogs_sbi_smf_info_t *__smf_info(const uint32_t *tacs, size_t num)
{
    ogs_sbi_smf_info_t *info = ogs_calloc(1, sizeof(*info));
    size_t i;
    for (i = 0; i < num; i++) {
        ogs_plmn_id_build(&info->nr_tai[i].plmn_id, 1, 1, 2);
        info->nr_tai[i].tac.v = tacs[i];
    }
    info->num_of_nr_tai = (int)num;
    return info;
}

static bool __serves_smf_info(const void *candidate, const ogs_5gs_tai_t *tai)
{
    return ogs_sbi_check_smf_info_tai((ogs_sbi_smf_info_t *)candidate, (ogs_5gs_tai_t *)tai);
}

/*
 * Case 8916070b7dbe: the MB-SMF that is chosen covers every TAI of the MBS service area, wherever it comes in the list
 * of candidates.
 * Basis: TS 23.247 V19.3.0 clause 7.1.1.2: “NEF/MBSF discovers MB-SMF candidates and selects MB-SMF as ingress control node, possibly based on MBS service area.”
 */
static bool test_select_covering_mb_smf(unit_test_ctx *ctx)
{
    static const uint32_t tacs_a[] = { 1, 2 };
    static const uint32_t tacs_b[] = { 1, 2, 3, 4 };
    ogs_sbi_smf_info_t *a = __smf_info(tacs_a, 2), *b = __smf_info(tacs_b, 4);
    const void *candidates[] = { a, b };
    ogs_5gs_tai_t tais[3];
    size_t chosen = 99, i;

    for (i = 0; i < 3; i++) {
        memset(&tais[i], 0, sizeof(tais[i]));
        ogs_plmn_id_build(&tais[i].plmn_id, 1, 1, 2);
        tais[i].tac.v = (uint32_t)(i + 1);
    }

    /* TACs 1 to 3: only the second candidate covers them all */
    UT_ENUM_EQUAL(_mbs_area_select(tais, 3, candidates, 2, __serves_smf_info, &chosen), MBS_AREA_SELECT_ONE);
    UT_SIZE_T_EQUAL(chosen, 1);

    /* TACs 1 and 2: the first candidate covers them, and it is the first that does */
    UT_ENUM_EQUAL(_mbs_area_select(tais, 2, candidates, 2, __serves_smf_info, &chosen), MBS_AREA_SELECT_ONE);
    UT_SIZE_T_EQUAL(chosen, 0);

    ogs_free(a);
    ogs_free(b);
    return true;
}

/*
 * Cases 02adb1b52687 and 8916070b7dbe: an MBS service area that every MB-SMF serves in part, and no single MB-SMF in
 * whole, is refused as an area that cannot be covered by the MB-SMF service area of a single MB-SMF.
 * Basis: TS 23.247 V19.3.0 clause 7.1.1.2: “If the NEF/MBSF discovers MB-SMF candidates based on MBS service area, and the MBS service area is not covered by the MB-SMF service area of a single MB-SMF, the NEF/MBSF rejects the MBS session creation with an error information indicating that the MBS service area cannot be covered by the MB-SMF service area of a single MB-SMF.”
 */
static bool test_select_area_not_covered_by_a_single_mb_smf(unit_test_ctx *ctx)
{
    static const uint32_t tacs_a[] = { 1, 2 };
    static const uint32_t tacs_b[] = { 3, 4 };
    ogs_sbi_smf_info_t *a = __smf_info(tacs_a, 2), *b = __smf_info(tacs_b, 2);
    const void *candidates[] = { a, b };
    ogs_5gs_tai_t tais[2];
    size_t chosen = 99, i;

    for (i = 0; i < 2; i++) {
        memset(&tais[i], 0, sizeof(tais[i]));
        ogs_plmn_id_build(&tais[i].plmn_id, 1, 1, 2);
    }
    tais[0].tac.v = 2;
    tais[1].tac.v = 3;

    UT_ENUM_EQUAL(_mbs_area_select(tais, 2, candidates, 2, __serves_smf_info, &chosen), MBS_AREA_SELECT_TOO_LARGE);
    UT_SIZE_T_EQUAL(chosen, 99);
    UT_STR_EQUAL(_mbs_area_select_cause(MBS_AREA_SELECT_TOO_LARGE), "MBS_SERVICE_AREA_TOO_LARGE");

    ogs_free(a);
    ogs_free(b);
    return true;
}

/*
 * A TAI that no MB-SMF serves leaves the area unsupported, whether or not other TAIs of it are served.
 * Basis: TS 29.580 V19.6.0 clause 6.2.6.3.5: “Indicates that the requested MBS Service Area is not supported by the 3GPP Core Network.”
 */
static bool test_select_area_not_supported(unit_test_ctx *ctx)
{
    static const uint32_t tacs_a[] = { 1, 2 };
    ogs_sbi_smf_info_t *a = __smf_info(tacs_a, 2);
    const void *candidates[] = { a };
    ogs_5gs_tai_t tais[2];
    size_t chosen = 99, i;

    for (i = 0; i < 2; i++) {
        memset(&tais[i], 0, sizeof(tais[i]));
        ogs_plmn_id_build(&tais[i].plmn_id, 1, 1, 2);
    }
    tais[0].tac.v = 1;
    tais[1].tac.v = 77;

    UT_ENUM_EQUAL(_mbs_area_select(tais, 2, candidates, 1, __serves_smf_info, &chosen), MBS_AREA_SELECT_NOT_SUPPORTED);
    UT_STR_EQUAL(_mbs_area_select_cause(MBS_AREA_SELECT_NOT_SUPPORTED), "MBS_SERVICE_AREA_NOT_SUPPORTED");
    /* no candidate at all */
    UT_ENUM_EQUAL(_mbs_area_select(tais, 2, NULL, 0, __serves_smf_info, &chosen), MBS_AREA_SELECT_NOT_SUPPORTED);
    UT_PTR_NULL(_mbs_area_select_cause(MBS_AREA_SELECT_ONE));

    ogs_free(a);
    return true;
}

/* An MB-SMF that registered no MB-SMF service area is not held to one, so it covers any area. */
static bool test_select_mb_smf_without_registered_area(unit_test_ctx *ctx)
{
    static const uint32_t tacs_a[] = { 1 };
    ogs_sbi_smf_info_t *a = __smf_info(tacs_a, 1), *open = __smf_info(NULL, 0);
    const void *candidates[] = { a, open };
    ogs_5gs_tai_t tai;
    size_t chosen = 99;

    memset(&tai, 0, sizeof(tai));
    ogs_plmn_id_build(&tai.plmn_id, 1, 1, 2);
    tai.tac.v = 9;

    UT_ENUM_EQUAL(_mbs_area_select(&tai, 1, candidates, 2, __serves_smf_info, &chosen), MBS_AREA_SELECT_ONE);
    UT_SIZE_T_EQUAL(chosen, 1);

    ogs_free(a);
    ogs_free(open);
    return true;
}

/* The TAIs of an MBS service area are those listed and those of its cell lists, each once. */
static bool test_collect_tais_of_area(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_service_area_t *area = mb_smf_sc_mbs_service_area_new();
    mb_smf_sc_tai_t *listed = mb_smf_sc_tai_new(1, 1, 5, NULL);
    mb_smf_sc_tai_t *again = mb_smf_sc_tai_new(1, 1, 5, NULL);
    mb_smf_sc_ncgi_tai_t *cells = mb_smf_sc_ncgi_tai_new();
    ogs_5gs_tai_t *tais = NULL;
    size_t num;

    ogs_list_add(&area->tais, listed);
    ogs_list_add(&area->tais, again);
    mb_smf_sc_tai_set_plmn(&cells->tai, 1, 1);
    mb_smf_sc_tai_set_tac(&cells->tai, 6);
    ogs_list_add(&area->ncgi_tais, cells);

    num = _mbs_service_area_collect_tais(area, &tais);
    UT_SIZE_T_EQUAL(num, 2);
    UT_PTR_NOT_NULL(tais);
    UT_INT_EQUAL(tais[0].tac.v, 5);
    UT_INT_EQUAL(tais[1].tac.v, 6);
    ogs_free(tais);

    UT_SIZE_T_EQUAL(_mbs_service_area_collect_tais(NULL, &tais), 0);
    UT_PTR_NULL(tais);

    mb_smf_sc_mbs_service_area_delete(area);
    return true;
}

/* A session for a multicast service in the area that holds the given TACs of PLMN 001-01, sent as a Create. */
static _priv_mbs_session_t *__session_with_area(const uint32_t *tacs, size_t num)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    size_t i;
    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    if (num > 0) {
        session->session.mbs_service_area = mb_smf_sc_mbs_service_area_new();
        for (i = 0; i < num; i++) ogs_list_add(&session->session.mbs_service_area->tais, mb_smf_sc_tai_new(1, 1, tacs[i], NULL));
    }
    return session;
}

/*
 * Case 02adb1b52687: where the library cannot read the answer of the NRF (no NRF, or the discovery is the SCP's), the Create of a
 * session with an MBS service area asks for the MB-SMF that serves the first TAI of the area.
 * Basis: TS 23.247 V19.3.0 clause 7.1.1.2: “NEF/MBSF discovers MB-SMF candidates and selects MB-SMF as ingress control node, possibly based on MBS service area.”
 */
static bool test_create_without_nrf_asks_for_the_first_tai(unit_test_ctx *ctx)
{
    static const uint32_t tacs[] = { 5, 6 };
    _priv_mbs_session_t *session = __session_with_area(tacs, 2);
    ogs_5gs_tai_t tai;

    ogs_sbi_self()->nrf_instance = NULL;
    ut_sent_clear();
    _mbs_session_send_create(session);

    UT_SIZE_T_EQUAL(ut_sent_count(), 1);
    UT_BOOL_FALSE(ut_sent_discover_only(0));
    UT_BOOL_TRUE(ut_sent_discovery_tai(0, &tai));
    UT_INT_EQUAL(tai.tac.v, 5);

    ut_sent_clear();
    _mbs_session_delete(session);
    return true;
}

/*
 * Cases 02adb1b52687 and 8916070b7dbe: with an NRF whose answer the library reads, the Create of a session with an MBS service area
 * asks the NRF for the MB-SMF candidates and does not narrow it to one TAI: the MB-SMF is chosen among the candidates for the whole
 * area.
 * Basis: TS 23.247 V19.3.0 clause 7.1.1.2: “NEF/MBSF discovers MB-SMF candidates and selects MB-SMF as ingress control node, possibly based on MBS service area.”
 */
static bool test_create_with_nrf_reads_the_candidates(unit_test_ctx *ctx)
{
    static const uint32_t tacs[] = { 5, 6 };
    _priv_mbs_session_t *session = __session_with_area(tacs, 2);
    ogs_sbi_nf_instance_t *saved = ogs_sbi_self()->nrf_instance;
    ogs_sbi_client_delegated_mode_e saved_mode = ogs_sbi_self()->client_delegated_config.nrf.disc;

    ogs_sbi_self()->nrf_instance = (ogs_sbi_nf_instance_t *)session; /* only its presence is read */
    ogs_sbi_self()->client_delegated_config.nrf.disc = OGS_SBI_CLIENT_DELEGATED_NO;
    ut_sent_clear();
    _mbs_session_send_create(session);

    UT_SIZE_T_EQUAL(ut_sent_count(), 1);
    UT_BOOL_TRUE(ut_sent_discover_only(0));
    UT_BOOL_FALSE(ut_sent_discovery_tai(0, NULL));

    /* The discovery is the SCP's: the library does not see the candidates, so it asks for the first TAI. */
    ut_sent_clear();
    ogs_sbi_self()->client_delegated_config.nrf.disc = OGS_SBI_CLIENT_DELEGATED_YES;
    _mbs_session_send_create(session);
    UT_SIZE_T_EQUAL(ut_sent_count(), 1);
    UT_BOOL_FALSE(ut_sent_discover_only(0));
    UT_BOOL_TRUE(ut_sent_discovery_tai(0, NULL));

    ogs_sbi_self()->nrf_instance = saved;
    ogs_sbi_self()->client_delegated_config.nrf.disc = saved_mode;
    ut_sent_clear();
    _mbs_session_delete(session);
    return true;
}

/* A session without an MBS service area is discovered as it was: the NRF candidates are not read for it and no TAI is asked for. */
static bool test_create_without_area_is_discovered_as_before(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __session_with_area(NULL, 0);
    ogs_sbi_nf_instance_t *saved = ogs_sbi_self()->nrf_instance;

    ogs_sbi_self()->nrf_instance = (ogs_sbi_nf_instance_t *)session;
    ut_sent_clear();
    _mbs_session_send_create(session);

    UT_SIZE_T_EQUAL(ut_sent_count(), 1);
    UT_BOOL_FALSE(ut_sent_discover_only(0));
    UT_BOOL_FALSE(ut_sent_discovery_tai(0, NULL));

    ogs_sbi_self()->nrf_instance = saved;
    ut_sent_clear();
    _mbs_session_delete(session);
    return true;
}

/*
 * The refusal of an area carries the cause of the condition: the area cannot be covered by a single MB-SMF, or it is not supported
 * (a 403, like the other refusals of an MBS service area).
 * Basis: TS 29.580 V19.6.0 clause 6.2.7.3: “Indicates that the requested MBS Service Area is not supported by the 3GPP Core Network.”
 */
static bool test_area_refusal_problem_details(unit_test_ctx *ctx)
{
    OpenAPI_problem_details_t *large = _mbs_area_refusal(MBS_AREA_SELECT_TOO_LARGE);
    OpenAPI_problem_details_t *unsupported = _mbs_area_refusal(MBS_AREA_SELECT_NOT_SUPPORTED);

    UT_PTR_NOT_NULL(large);
    UT_BOOL_TRUE(large->is_status);
    UT_INT_EQUAL(large->status, 403);
    UT_STR_EQUAL(large->cause, "MBS_SERVICE_AREA_TOO_LARGE");
    UT_PTR_NOT_NULL(unsupported);
    UT_INT_EQUAL(unsupported->status, 403);
    UT_STR_EQUAL(unsupported->cause, "MBS_SERVICE_AREA_NOT_SUPPORTED");
    UT_PTR_NULL(_mbs_area_refusal(MBS_AREA_SELECT_ONE));

    OpenAPI_problem_details_free(large);
    OpenAPI_problem_details_free(unsupported);
    return true;
}

/* Only the Create of a session with an area, whose discovery is not narrowed to one TAI, is handled by the choice among candidates. */
static bool test_area_for_selection_is_the_create_only(unit_test_ctx *ctx)
{
    static const uint32_t tacs[] = { 5 };
    _priv_mbs_session_t *session = __session_with_area(tacs, 1);
    ogs_sbi_request_t request;
    ogs_sbi_xact_t xact;
    ogs_sbi_discovery_option_t option;

    memset(&request, 0, sizeof(request));
    memset(&xact, 0, sizeof(xact));
    memset(&option, 0, sizeof(option));
    xact.request = &request;
    xact.discovery_option = &option;

    request.h.method = (char *)OGS_SBI_HTTP_METHOD_POST;
    UT_PTR_NOT_NULL(_mbs_area_for_selection(&xact, session->session.mbs_service_area));

    request.h.resource.component[1] = (char *)"some-session";
    UT_PTR_NULL(_mbs_area_for_selection(&xact, session->session.mbs_service_area));
    request.h.resource.component[1] = NULL;

    request.h.method = (char *)OGS_SBI_HTTP_METHOD_PATCH;
    UT_PTR_NULL(_mbs_area_for_selection(&xact, session->session.mbs_service_area));
    request.h.method = (char *)OGS_SBI_HTTP_METHOD_POST;

    option.tai_presence = true;
    UT_PTR_NULL(_mbs_area_for_selection(&xact, session->session.mbs_service_area));
    option.tai_presence = false;

    UT_PTR_NULL(_mbs_area_for_selection(&xact, NULL));
    _mbs_session_delete(session);
    session = __session_with_area(NULL, 0);
    UT_PTR_NULL(_mbs_area_for_selection(&xact, session->session.mbs_service_area));
    _mbs_session_delete(session);
    return true;
}


/*
 * Case 8916070b7dbe: the MBS service area that no single MB-SMF covers is divided into groups that one MB-SMF serves each: the
 * candidate that serves the most of the TAIs that are left makes the next group, and a TAI that no MB-SMF serves is in no group.
 * Basis: TS 23.247 V19.3.0 clause 7.1.1.2: “Based on the MB-SMF service areas received from the NRF, the NEF/MBSF may divide the requested MBS service area into several groups of MBS service area, while each group can be served by one MB-SMF.”
 */
static bool test_group_tais_by_mb_smf(unit_test_ctx *ctx)
{
    static const uint32_t tacs_a[] = { 1, 2 };
    static const uint32_t tacs_b[] = { 3, 4 };
    static const uint32_t tacs_c[] = { 4, 5 };
    ogs_sbi_smf_info_t *a = __smf_info(tacs_a, 2), *b = __smf_info(tacs_b, 2), *c = __smf_info(tacs_c, 2);
    const void *candidates[] = { a, b, c };
    ogs_5gs_tai_t tais[6];
    size_t group_of[6], i;

    for (i = 0; i < 6; i++) {
        memset(&tais[i], 0, sizeof(tais[i]));
        ogs_plmn_id_build(&tais[i].plmn_id, 1, 1, 2);
    }
    tais[0].tac.v = 1;
    tais[1].tac.v = 3;
    tais[2].tac.v = 4;
    tais[3].tac.v = 5;
    tais[4].tac.v = 2;
    tais[5].tac.v = 77;

    UT_SIZE_T_EQUAL(_mbs_area_group_tais(tais, 6, candidates, 3, __serves_smf_info, group_of), 3);
    /* TACs 1 and 2 go to the first MB-SMF, 3 and 4 to the second, 5 to the third, and 77 to none */
    UT_SIZE_T_EQUAL(group_of[0], 0);
    UT_SIZE_T_EQUAL(group_of[4], 0);
    UT_SIZE_T_EQUAL(group_of[1], 1);
    UT_SIZE_T_EQUAL(group_of[2], 1);
    UT_SIZE_T_EQUAL(group_of[3], 2);
    UT_SIZE_T_EQUAL(group_of[5], SIZE_MAX);

    /* no candidate: no group */
    UT_SIZE_T_EQUAL(_mbs_area_group_tais(tais, 6, NULL, 0, __serves_smf_info, group_of), 0);
    UT_SIZE_T_EQUAL(group_of[0], SIZE_MAX);

    ogs_free(a);
    ogs_free(b);
    ogs_free(c);
    return true;
}

/* The groups are MBS service areas that hold the TAIs and the cell list entries of the area that fall in them, each once. */
static bool test_groups_of_an_area_hold_its_tais_and_cells(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_service_area_t *area = mb_smf_sc_mbs_service_area_new();
    mb_smf_sc_ncgi_tai_t *cells = mb_smf_sc_ncgi_tai_new();
    mb_smf_sc_mbs_service_area_groups_t *groups;
    ogs_5gs_tai_t *tais = NULL;
    size_t num, group_of[3];
    mb_smf_sc_tai_t *tai;

    ogs_list_add(&area->tais, mb_smf_sc_tai_new(1, 1, 1, NULL));
    ogs_list_add(&area->tais, mb_smf_sc_tai_new(1, 1, 3, NULL));
    mb_smf_sc_tai_set_plmn(&cells->tai, 1, 1);
    mb_smf_sc_tai_set_tac(&cells->tai, 2);
    ogs_list_add(&area->ncgi_tais, cells);

    num = _mbs_service_area_collect_tais(area, &tais);
    UT_SIZE_T_EQUAL(num, 3);
    /* the TAIs are in the order 1, 3 and 2 (the listed ones, then the cell list): 1 and 2 are served together, and 3 by another */
    group_of[0] = 0;
    group_of[1] = 1;
    group_of[2] = 0;

    groups = _mbs_area_groups_build(area, tais, num, group_of, 2);
    UT_PTR_NOT_NULL(groups);
    UT_SIZE_T_EQUAL(groups->count, 2);
    UT_SIZE_T_EQUAL(ogs_list_count(&groups->areas[0]->tais), 1);
    UT_SIZE_T_EQUAL(ogs_list_count(&groups->areas[0]->ncgi_tais), 1);
    tai = ogs_list_first(&groups->areas[0]->tais);
    UT_INT_EQUAL(tai->tac, 1);
    UT_SIZE_T_EQUAL(ogs_list_count(&groups->areas[1]->tais), 1);
    UT_SIZE_T_EQUAL(ogs_list_count(&groups->areas[1]->ncgi_tais), 0);
    tai = ogs_list_first(&groups->areas[1]->tais);
    UT_INT_EQUAL(tai->tac, 3);

    UT_PTR_NULL(_mbs_area_groups_build(area, tais, num, group_of, 0));
    UT_PTR_NULL(_mbs_area_groups_build(NULL, tais, num, group_of, 2));

    _mbs_area_groups_free(groups);
    _mbs_area_groups_free(NULL);
    ogs_free(tais);
    mb_smf_sc_mbs_service_area_delete(area);
    return true;
}

/* A TMGI for the given TACs of PLMN 001-01, or for no area when there are none. */
static _priv_tmgi_t *__tmgi_with_area(const uint32_t *tacs, size_t num)
{
    _priv_tmgi_t *tmgi = _tmgi_create(NULL, NULL);
    size_t i;

    if (num > 0) {
        mb_smf_sc_mbs_service_area_t *area = mb_smf_sc_mbs_service_area_new();
        for (i = 0; i < num; i++) ogs_list_add(&area->tais, mb_smf_sc_tai_new(1, 1, tacs[i], NULL));
        mb_smf_sc_tmgi_set_mbs_service_area(_priv_tmgi_to_public(tmgi), area);
        mb_smf_sc_mbs_service_area_delete(area);
    }
    return tmgi;
}

/*
 * Case 02adb1b52687: where the library cannot read the answer of the NRF, the allocation of a TMGI for an MBS service area asks for
 * the MB-SMF that serves the first TAI of the area. TmgiAllocate carries only the number of TMGIs, so the area is not in the request.
 * Basis: TS 23.247 V19.3.0 clause 7.1.1.2: “NEF/MBSF discovers and selects an MB-SMF using NRF or based on local configuration, possibly based on MBS service area.”
 */
static bool test_tmgi_without_nrf_asks_for_the_first_tai(unit_test_ctx *ctx)
{
    static const uint32_t tacs[] = { 5, 6 };
    _priv_tmgi_t *tmgi = __tmgi_with_area(tacs, 2);
    ogs_5gs_tai_t tai;

    ogs_sbi_self()->nrf_instance = NULL;
    ut_sent_clear();
    _tmgi_send_allocate(tmgi);

    UT_SIZE_T_EQUAL(ut_sent_count(), 1);
    UT_ENUM_EQUAL(ut_sent_service(0), OpenAPI_service_name_nmbsmf_tmgi);
    UT_BOOL_FALSE(ut_sent_discover_only(0));
    UT_BOOL_TRUE(ut_sent_discovery_tai(0, &tai));
    UT_INT_EQUAL(tai.tac.v, 5);
    UT_PTR_NOT_NULL(strstr(ut_sent_request(0)->http.content, "\"tmgiNumber\":1"));
    UT_PTR_NULL(strstr(ut_sent_request(0)->http.content, "mbsServiceArea"));

    ut_sent_clear();
    _tmgi_free(tmgi);
    return true;
}

/*
 * Cases 02adb1b52687 and 8916070b7dbe: with an NRF whose answer the library reads, the allocation of a TMGI for an MBS service area
 * asks the NRF for the MB-SMF candidates and does not narrow it to one TAI: the MB-SMF is chosen among them for the whole area, or the
 * allocation is refused when none covers it.
 * Basis: TS 23.247 V19.3.0 clause 7.1.1.2: “If the NEF/MBSF discovers MB-SMF candidates based on MBS service area, and the MBS service area cannot be covered by the MB-SMF service area of a single MB-SMF, the NEF/MBSF rejects the TMGI allocation with an error information indicating that the MBS service area cannot be covered by the MB-SMF service area of a single MB-SMF.”
 */
static bool test_tmgi_with_nrf_reads_the_candidates(unit_test_ctx *ctx)
{
    static const uint32_t tacs[] = { 5, 6 };
    _priv_tmgi_t *tmgi = __tmgi_with_area(tacs, 2);
    ogs_sbi_nf_instance_t *saved = ogs_sbi_self()->nrf_instance;
    ogs_sbi_client_delegated_mode_e saved_mode = ogs_sbi_self()->client_delegated_config.nrf.disc;

    ogs_sbi_self()->nrf_instance = (ogs_sbi_nf_instance_t *)tmgi; /* only its presence is read */
    ogs_sbi_self()->client_delegated_config.nrf.disc = OGS_SBI_CLIENT_DELEGATED_NO;
    ut_sent_clear();
    _tmgi_send_allocate(tmgi);

    UT_SIZE_T_EQUAL(ut_sent_count(), 1);
    UT_BOOL_TRUE(ut_sent_discover_only(0));
    UT_BOOL_FALSE(ut_sent_discovery_tai(0, NULL));

    /* The discovery is the SCP's: the library does not see the candidates, so it asks for the first TAI. */
    ut_sent_clear();
    ogs_sbi_self()->client_delegated_config.nrf.disc = OGS_SBI_CLIENT_DELEGATED_YES;
    _tmgi_send_allocate(tmgi);
    UT_SIZE_T_EQUAL(ut_sent_count(), 1);
    UT_BOOL_FALSE(ut_sent_discover_only(0));
    UT_BOOL_TRUE(ut_sent_discovery_tai(0, NULL));

    ogs_sbi_self()->nrf_instance = saved;
    ogs_sbi_self()->client_delegated_config.nrf.disc = saved_mode;
    ut_sent_clear();
    _tmgi_free(tmgi);
    return true;
}

/* A TMGI without an MBS service area is discovered as it was: the NRF candidates are not read for it and no TAI is asked for. */
static bool test_tmgi_without_area_is_discovered_as_before(unit_test_ctx *ctx)
{
    _priv_tmgi_t *tmgi = __tmgi_with_area(NULL, 0);
    ogs_sbi_nf_instance_t *saved = ogs_sbi_self()->nrf_instance;

    ogs_sbi_self()->nrf_instance = (ogs_sbi_nf_instance_t *)tmgi;
    ut_sent_clear();
    _tmgi_send_allocate(tmgi);

    UT_SIZE_T_EQUAL(ut_sent_count(), 1);
    UT_BOOL_FALSE(ut_sent_discover_only(0));
    UT_BOOL_FALSE(ut_sent_discovery_tai(0, NULL));

    ogs_sbi_self()->nrf_instance = saved;
    ut_sent_clear();
    _tmgi_free(tmgi);
    return true;
}

/* TMGIs that are allocated together keep going together, but one that is for an MBS service area is a request of its own, as its MB-SMF is chosen by the area. */
static bool test_tmgi_with_area_is_a_request_of_its_own(unit_test_ctx *ctx)
{
    static const uint32_t tacs[] = { 5 };
    static const uint32_t other_tacs[] = { 7 };
    _priv_tmgi_t *plain1 = __tmgi_with_area(NULL, 0);
    _priv_tmgi_t *plain2 = __tmgi_with_area(NULL, 0);
    _priv_tmgi_t *area1 = __tmgi_with_area(tacs, 1);
    _priv_tmgi_t *area2 = __tmgi_with_area(other_tacs, 1);
    ogs_list_t new_list = {};
    ogs_5gs_tai_t tai;

    ogs_sbi_self()->nrf_instance = NULL;
    ut_sent_clear();
    ogs_list_add(&new_list, plain1);
    ogs_list_add(&new_list, area1);
    ogs_list_add(&new_list, plain2);
    ogs_list_add(&new_list, area2);
    _tmgi_list_send_allocate(&new_list, NULL);

    UT_SIZE_T_EQUAL(ut_sent_count(), 3);
    /* the TMGIs without an area together */
    UT_BOOL_FALSE(ut_sent_discovery_tai(0, NULL));
    UT_PTR_NOT_NULL(strstr(ut_sent_request(0)->http.content, "\"tmgiNumber\":2"));
    /* each of the others for its own area */
    UT_BOOL_TRUE(ut_sent_discovery_tai(1, &tai));
    UT_INT_EQUAL(tai.tac.v, 5);
    UT_PTR_NOT_NULL(strstr(ut_sent_request(1)->http.content, "\"tmgiNumber\":1"));
    UT_BOOL_TRUE(ut_sent_discovery_tai(2, &tai));
    UT_INT_EQUAL(tai.tac.v, 7);
    UT_PTR_NOT_NULL(strstr(ut_sent_request(2)->http.content, "\"tmgiNumber\":1"));

    ut_sent_clear();
    _tmgi_free(plain1);
    _tmgi_free(plain2);
    _tmgi_free(area1);
    _tmgi_free(area2);
    return true;
}

/* The choice among candidates is made for the allocation of a TMGI, a POST on the collection of TMGIs, as it is for the create of a session. */
static bool test_area_for_selection_covers_the_tmgi_allocation(unit_test_ctx *ctx)
{
    static const uint32_t tacs[] = { 5 };
    _priv_tmgi_t *tmgi = __tmgi_with_area(tacs, 1);
    ogs_sbi_request_t request;
    ogs_sbi_xact_t xact;
    ogs_sbi_discovery_option_t option;

    memset(&request, 0, sizeof(request));
    memset(&xact, 0, sizeof(xact));
    memset(&option, 0, sizeof(option));
    xact.request = &request;
    xact.discovery_option = &option;
    request.h.method = (char *)OGS_SBI_HTTP_METHOD_POST;
    request.h.resource.component[0] = (char *)OGS_SBI_RESOURCE_NAME_TMGI;

    UT_PTR_NOT_NULL(_mbs_area_for_selection(&xact, tmgi->mbs_service_area));
    /* the area is the copy that the TMGI holds: it is replaced and cleared with the setter */
    UT_PTR_NOT_NULL(tmgi->mbs_service_area);
    mb_smf_sc_tmgi_set_mbs_service_area(_priv_tmgi_to_public(tmgi), NULL);
    UT_PTR_NULL(tmgi->mbs_service_area);
    UT_PTR_NULL(_mbs_area_for_selection(&xact, tmgi->mbs_service_area));

    _tmgi_free(tmgi);
    return true;
}

static const unit_test_t test_create_without_nrf_asks_for_the_first_tai_desc = {
    .name = "mbs-area-select: without an NRF the Create asks for the MB-SMF of the first TAI of the area",
    .fn = test_create_without_nrf_asks_for_the_first_tai
};
static const unit_test_t test_create_with_nrf_reads_the_candidates_desc = {
    .name = "mbs-area-select: with an NRF the Create reads the MB-SMF candidates for the whole area",
    .fn = test_create_with_nrf_reads_the_candidates
};
static const unit_test_t test_create_without_area_is_discovered_as_before_desc = {
    .name = "mbs-area-select: a Create without an MBS service area is discovered as before",
    .fn = test_create_without_area_is_discovered_as_before
};
static const unit_test_t test_area_refusal_problem_details_desc = {
    .name = "mbs-area-select: the refusal of an area carries its cause in the problem details of a 403",
    .fn = test_area_refusal_problem_details
};
static const unit_test_t test_area_for_selection_is_the_create_only_desc = {
    .name = "mbs-area-select: only the Create of a session with an area is handled by the choice among candidates",
    .fn = test_area_for_selection_is_the_create_only
};

static const unit_test_t test_select_covering_mb_smf_desc = {
    .name = "mbs-area-select: the MB-SMF chosen covers every TAI of the MBS service area",
    .fn = test_select_covering_mb_smf
};
static const unit_test_t test_select_area_not_covered_by_a_single_mb_smf_desc = {
    .name = "mbs-area-select: an MBS service area that no single MB-SMF covers is too large",
    .fn = test_select_area_not_covered_by_a_single_mb_smf
};
static const unit_test_t test_select_area_not_supported_desc = {
    .name = "mbs-area-select: an MBS service area with a TAI that no MB-SMF serves is not supported",
    .fn = test_select_area_not_supported
};
static const unit_test_t test_select_mb_smf_without_registered_area_desc = {
    .name = "mbs-area-select: an MB-SMF that registered no service area is not held to one",
    .fn = test_select_mb_smf_without_registered_area
};
static const unit_test_t test_collect_tais_of_area_desc = {
    .name = "mbs-area-select: the TAIs of an MBS service area are those listed and those of its cell lists, each once",
    .fn = test_collect_tais_of_area
};

static const unit_test_t test_group_tais_by_mb_smf_desc = {
    .name = "mbs-area-select: the TAIs of an area are divided into groups that one MB-SMF serves each",
    .fn = test_group_tais_by_mb_smf
};
static const unit_test_t test_groups_of_an_area_hold_its_tais_and_cells_desc = {
    .name = "mbs-area-select: the groups of an area hold its TAIs and cell list entries, each once",
    .fn = test_groups_of_an_area_hold_its_tais_and_cells
};
static const unit_test_t test_tmgi_without_nrf_asks_for_the_first_tai_desc = {
    .name = "mbs-area-select: without an NRF the TMGI allocation asks for the MB-SMF of the first TAI of the area",
    .fn = test_tmgi_without_nrf_asks_for_the_first_tai
};
static const unit_test_t test_tmgi_with_nrf_reads_the_candidates_desc = {
    .name = "mbs-area-select: with an NRF the TMGI allocation reads the MB-SMF candidates for the whole area",
    .fn = test_tmgi_with_nrf_reads_the_candidates
};
static const unit_test_t test_tmgi_without_area_is_discovered_as_before_desc = {
    .name = "mbs-area-select: a TMGI allocation without an MBS service area is discovered as before",
    .fn = test_tmgi_without_area_is_discovered_as_before
};
static const unit_test_t test_tmgi_with_area_is_a_request_of_its_own_desc = {
    .name = "mbs-area-select: a TMGI for an MBS service area is a request of its own",
    .fn = test_tmgi_with_area_is_a_request_of_its_own
};
static const unit_test_t test_area_for_selection_covers_the_tmgi_allocation_desc = {
    .name = "mbs-area-select: the choice among candidates covers the allocation of a TMGI",
    .fn = test_area_for_selection_covers_the_tmgi_allocation
};

__attribute__ ((constructor))
static void _init_session_area_select_tests()
{
    register_unit_test(&test_select_covering_mb_smf_desc);
    register_unit_test(&test_select_area_not_covered_by_a_single_mb_smf_desc);
    register_unit_test(&test_select_area_not_supported_desc);
    register_unit_test(&test_select_mb_smf_without_registered_area_desc);
    register_unit_test(&test_collect_tais_of_area_desc);
    register_unit_test(&test_create_without_nrf_asks_for_the_first_tai_desc);
    register_unit_test(&test_create_with_nrf_reads_the_candidates_desc);
    register_unit_test(&test_create_without_area_is_discovered_as_before_desc);
    register_unit_test(&test_area_refusal_problem_details_desc);
    register_unit_test(&test_area_for_selection_is_the_create_only_desc);
    register_unit_test(&test_group_tais_by_mb_smf_desc);
    register_unit_test(&test_groups_of_an_area_hold_its_tais_and_cells_desc);
    register_unit_test(&test_tmgi_without_nrf_asks_for_the_first_tai_desc);
    register_unit_test(&test_tmgi_with_nrf_reads_the_candidates_desc);
    register_unit_test(&test_tmgi_without_area_is_discovered_as_before_desc);
    register_unit_test(&test_tmgi_with_area_is_a_request_of_its_own_desc);
    register_unit_test(&test_area_for_selection_covers_the_tmgi_allocation_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
