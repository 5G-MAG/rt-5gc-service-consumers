/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The Nmbsmf_MBSSession consumer of the MBSF, the AF and the NEF, run on the library sources as they are: what the
 * library sends for an MBS Session, and what it makes of the answers of the MB-SMF.
 * Basis: 3GPP TS 29.532 V19.3.0, clauses 5.3.2.2 and 5.3.2.3.
 * Baseline: TS 29.532 V19.3.0, TS 29.571 V19.8.0
 */
#include <stdbool.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/create_req_data.h"
#include "openapi/model/create_rsp_data.h"

#include "priv_mbs-session.h"
#include "nmbsmf-mbs-session-build.h"
#include "nmbsmf-mbs-session-handle.h"

#include "real-session-seams.h"
#include "unit-test.h"

#define UT_LOCATION "http://127.0.0.10:7777/nmbsmf-mbssession/v1/mbs-sessions/3f1c"

/* A POST response of the MB-SMF that holds the given JSON as its CreateRspData, as the library would receive it. */
static ogs_sbi_message_t *__create_response(const char *json_text)
{
    ogs_sbi_message_t *message = ogs_calloc(1, sizeof(*message));
    message->res_status = OGS_SBI_HTTP_STATUS_CREATED;
    message->http.location = ogs_strdup(UT_LOCATION);
    cJSON *json = cJSON_Parse(json_text);
    if (json) {
        message->CreateRspData = OpenAPI_create_rsp_data_parseFromJSON(json);
        cJSON_Delete(json);
    }
    return message;
}

static void __free_response(ogs_sbi_message_t *message)
{
    if (!message) return;
    if (message->CreateRspData) OpenAPI_create_rsp_data_free(message->CreateRspData);
    if (message->http.location) ogs_free(message->http.location);
    ogs_free(message);
}

/* The session of a consumer: a multicast MBS Session identified by its SSM, for a location dependent service. */
static _priv_mbs_session_t *__new_location_dependent_session(bool location_dependent)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.tmgi_req = false;
    session->session.location_dependent = location_dependent;
    return session;
}

#define UT_RSP_SSM \
    "\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}}"

/*
 * Case e73d1e2e7f61: the response of the MB-SMF carries the Area Session ID of a location dependent session, and the
 * consumer keeps it: it names that part of the session in the operations that follow.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.2.1: “- the Area Session ID allocated by the MB-SMF for the MBS session and MBS service area, for a location-dependent MBS session;”
 */
static bool test_create_response_area_session_id(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_location_dependent_session(true);
    ogs_sbi_message_t *message = __create_response(
            "{\"mbsSession\":{" UT_RSP_SSM ",\"serviceType\":\"MULTICAST\",\"locationDependent\":true,"
            "\"areaSessionId\":9}}");
    UT_PTR_NOT_NULL(message->CreateRspData);

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);

    UT_PTR_NOT_NULL(session->session.area_session_id);
    UT_INT_EQUAL(*session->session.area_session_id, 9);

    /* The copy kept as the version the MB-SMF accepted holds its own value (both are freed with the session). */
    UT_PTR_NOT_NULL(session->previous_session);
    UT_PTR_NOT_NULL(session->previous_session->area_session_id);
    UT_INT_EQUAL(*session->previous_session->area_session_id, 9);
    UT_BOOL_TRUE(session->previous_session->area_session_id != session->session.area_session_id);

    __free_response(message);
    _mbs_session_delete(session);
    return true;
}

/*
 * Case e73d1e2e7f61: an answer that leaves the Area Session ID out gives the consumer a session it cannot address by
 * area, so the creation is not taken as done.
 * Basis: TS 29.571 V19.8.0 clause 5.9.4.6: “This IE shall be present in a successful response to a request to create an instance of a Location dependent MBS session i.e. when the "locationDependent" attribute is present and set to "true" in the MBS session creation request.”
 */
static bool test_create_response_without_area_session_id(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_location_dependent_session(true);
    ogs_sbi_message_t *message = __create_response(
            "{\"mbsSession\":{" UT_RSP_SSM ",\"serviceType\":\"MULTICAST\",\"locationDependent\":true}}");
    UT_PTR_NOT_NULL(message->CreateRspData);

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_ERROR);
    UT_PTR_NULL(session->session.area_session_id);

    __free_response(message);
    _mbs_session_delete(session);
    return true;
}

/* A session that is not location dependent has no Area Session ID to keep. */
static bool test_create_response_not_location_dependent(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_location_dependent_session(false);
    ogs_sbi_message_t *message = __create_response(
            "{\"mbsSession\":{" UT_RSP_SSM ",\"serviceType\":\"MULTICAST\"}}");
    UT_PTR_NOT_NULL(message->CreateRspData);

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);
    UT_PTR_NULL(session->session.area_session_id);

    __free_response(message);
    _mbs_session_delete(session);
    return true;
}

static const unit_test_t test_create_response_area_session_id_desc = {
    .name = "nmbsmf-mbs-session: the Area Session ID of a location dependent MBS session is read from the Create response",
    .fn = test_create_response_area_session_id
};

static const unit_test_t test_create_response_without_area_session_id_desc = {
    .name = "nmbsmf-mbs-session: a Create response of a location dependent session without an Area Session ID is no success",
    .fn = test_create_response_without_area_session_id
};

static const unit_test_t test_create_response_not_location_dependent_desc = {
    .name = "nmbsmf-mbs-session: a session that is not location dependent has no Area Session ID",
    .fn = test_create_response_not_location_dependent
};

__attribute__ ((constructor))
static void _init_session_nmbsmf_tests()
{
    register_unit_test(&test_create_response_area_session_id_desc);
    register_unit_test(&test_create_response_without_area_session_id_desc);
    register_unit_test(&test_create_response_not_location_dependent_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
