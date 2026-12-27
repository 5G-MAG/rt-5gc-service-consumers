/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The Area Session Policy ID of a location dependent MBS Session, that the MBSF, the NEF or the AF obtained from the PCF:
 * the consumer library gives it to the MB-SMF in the Create request, on the library sources as they are.
 * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.2.1.
 * Baseline: TS 29.532 V19.3.0
 */
#include <stdbool.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "context.h"
#include "priv_mbs-session.h"
#include "nmbsmf-mbs-session-build.h"

#include "real-session-seams.h"
#include "unit-test.h"

/* The body of the Create request that the library builds for a session, as JSON (the caller deletes it). */
static cJSON *__create_request_mbs_session_json(_priv_mbs_session_t *session, cJSON **whole)
{
    ogs_sbi_request_t *req = _nmbsmf_mbs_session_build_create((void*)session, NULL);
    if (!req) return NULL;
    *whole = cJSON_Parse(req->http.content);
    ogs_sbi_request_free(req);
    return *whole ? cJSON_GetObjectItemCaseSensitive(*whole, "mbsSession") : NULL;
}

/*
 * Case d7544f68143e: a location dependent MBS Session whose Area Session Policy ID the consumer obtained from the PCF is
 * created at the MB-SMF with that identifier.
 * Basis: TS 29.532 V19.3.0 clause 6.2.6.2.4: “This IE shall be present for a location-dependent MBS session if the AF/NEF/MBSF has obtained the Area Session Policy ID from the PCF (see clause 7.1.1.3 of 3GPP TS 23.247 [14]). When present, it shall contain the Area Session Policy ID assigned by the PCF to the location-dependent MBS session.”
 */
static bool test_create_request_area_session_policy_id(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.location_dependent = true;
    session->session.area_session_policy_id = ogs_calloc(1, sizeof(*session->session.area_session_policy_id));
    *session->session.area_session_policy_id = 4711;

    cJSON *whole = NULL;
    cJSON *mbs_session = __create_request_mbs_session_json(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    cJSON *policy_id = cJSON_GetObjectItemCaseSensitive(mbs_session, "areaSessionPolicyId");
    UT_PTR_NOT_NULL(policy_id);
    UT_BOOL_TRUE(cJSON_IsNumber(policy_id));
    UT_INT_EQUAL((int)policy_id->valuedouble, 4711);
    /* The Area Session ID is the one that the MB-SMF assigns: it is never sent. */
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(mbs_session, "areaSessionId"));
    cJSON_Delete(whole);
    _mbs_session_delete(session);
    return true;
}

/* A session whose consumer has not interacted with the PCF sends no Area Session Policy ID. */
static bool test_create_request_without_area_session_policy_id(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.location_dependent = true;

    cJSON *whole = NULL;
    cJSON *mbs_session = __create_request_mbs_session_json(session, &whole);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(mbs_session, "areaSessionPolicyId"));
    cJSON_Delete(whole);
    _mbs_session_delete(session);
    return true;
}

/*
 * The copy that the library keeps of the version the MB-SMF accepted holds its own Area Session Policy ID, equal to
 * that of the session; a source without one leaves none.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.2.1: “- Area Session Policy ID, for a location dependent MBS service, if the AF/NEF/MBSF has obtained the Area Session Policy ID from the PCF (see clause 7.1.1.3 of 3GPP TS 23.247 [14]).”
 */
static bool test_session_copy_holds_area_session_policy_id(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    mb_smf_sc_mbs_session_t *copy = NULL;
    session->session.area_session_policy_id = ogs_calloc(1, sizeof(*session->session.area_session_policy_id));
    *session->session.area_session_policy_id = 12;

    _mbs_session_public_copy(&copy, &session->session);
    UT_PTR_NOT_NULL(copy);
    UT_PTR_NOT_NULL(copy->area_session_policy_id);
    UT_BOOL_TRUE(copy->area_session_policy_id != session->session.area_session_policy_id);
    UT_INT_EQUAL(*copy->area_session_policy_id, 12);
    UT_BOOL_TRUE(_mbs_session_public_equal(&session->session, copy));

    *copy->area_session_policy_id = 13;
    UT_BOOL_FALSE(_mbs_session_public_equal(&session->session, copy));

    ogs_free(session->session.area_session_policy_id);
    session->session.area_session_policy_id = NULL;
    _mbs_session_public_copy(&copy, &session->session);
    UT_PTR_NULL(copy->area_session_policy_id);

    _mbs_session_public_clear(copy);
    ogs_free(copy);
    _mbs_session_delete(session);
    return true;
}

static const unit_test_t test_create_request_area_session_policy_id_desc = {
    .name = "nmbsmf-mbs-session: the Area Session Policy ID obtained from the PCF is sent in the Create request",
    .fn = test_create_request_area_session_policy_id
};

static const unit_test_t test_create_request_without_area_session_policy_id_desc = {
    .name = "nmbsmf-mbs-session: a Create request without an Area Session Policy ID sends none",
    .fn = test_create_request_without_area_session_policy_id
};

static const unit_test_t test_session_copy_holds_area_session_policy_id_desc = {
    .name = "nmbsmf-mbs-session: the copy of a session holds its own Area Session Policy ID",
    .fn = test_session_copy_holds_area_session_policy_id
};

__attribute__ ((constructor))
static void _init_session_area_policy_tests()
{
    register_unit_test(&test_create_request_area_session_policy_id_desc);
    register_unit_test(&test_create_request_without_area_session_policy_id_desc);
    register_unit_test(&test_session_copy_holds_area_session_policy_id_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
