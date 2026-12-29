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
#include "openapi/model/patch_item.h"

#include "context.h"
#include "priv_associated-session-id.h"
#include "priv_mbs-session.h"
#include "priv_tmgi.h"
#include "nmbsmf-mbs-session-build.h"
#include "nmbsmf-mbs-session-handle.h"
#include "nmbsmf-tmgi-handle.h"
#include "ref_count_sbi_object.h"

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

/*
 * The start and the termination time that a consumer sets on a session are sent in the Create. The copy that the library
 * keeps of the session (previous_session, the version the MB-SMF accepted) has to hold its own values: it shared the
 * start time with the session, which both free, and it kept no termination time, which made it differ from the session
 * it was copied from.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.2.1: “- MBS start time;”
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.2.1: “- MBS termination time;”
 */
static bool test_session_copy_holds_start_and_termination_time(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_location_dependent_session(false);
    mb_smf_sc_mbs_session_t *copy = NULL;

    session->session.start_time = ogs_calloc(1, sizeof(ogs_time_t));
    *session->session.start_time = ogs_time_from_sec(1767225600);
    session->session.termination_time = ogs_calloc(1, sizeof(ogs_time_t));
    *session->session.termination_time = ogs_time_from_sec(1767229200);

    _mbs_session_public_copy(&copy, &session->session);
    UT_PTR_NOT_NULL(copy);

    UT_PTR_NOT_NULL(copy->start_time);
    UT_BOOL_TRUE(copy->start_time != session->session.start_time);
    UT_BOOL_TRUE(*copy->start_time == *session->session.start_time);
    UT_PTR_NOT_NULL(copy->termination_time);
    UT_BOOL_TRUE(copy->termination_time != session->session.termination_time);
    UT_BOOL_TRUE(*copy->termination_time == *session->session.termination_time);
    UT_BOOL_TRUE(_mbs_session_public_equal(&session->session, copy));

    /* Copied again over a copy that holds values, it holds the new ones, and a source with none leaves none. */
    *session->session.start_time = ogs_time_from_sec(1767232800);
    _mbs_session_public_copy(&copy, &session->session);
    UT_BOOL_TRUE(*copy->start_time == ogs_time_from_sec(1767232800));
    UT_BOOL_TRUE(copy->start_time != session->session.start_time);

    ogs_free(session->session.start_time);
    session->session.start_time = NULL;
    ogs_free(session->session.termination_time);
    session->session.termination_time = NULL;
    _mbs_session_public_copy(&copy, &session->session);
    UT_PTR_NULL(copy->start_time);
    UT_PTR_NULL(copy->termination_time);

    _mbs_session_public_clear(copy);
    ogs_free(copy);
    _mbs_session_delete(session);
    return true;
}

/* The same on the path the library takes: the session kept after the answer of the MB-SMF holds its own times. */
static bool test_create_response_keeps_start_and_termination_time(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_location_dependent_session(false);
    session->session.start_time = ogs_calloc(1, sizeof(ogs_time_t));
    *session->session.start_time = ogs_time_from_sec(1767225600);
    session->session.termination_time = ogs_calloc(1, sizeof(ogs_time_t));
    *session->session.termination_time = ogs_time_from_sec(1767229200);

    ogs_sbi_message_t *message = __create_response(
            "{\"mbsSession\":{" UT_RSP_SSM ",\"serviceType\":\"MULTICAST\"}}");
    UT_PTR_NOT_NULL(message->CreateRspData);

    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);

    UT_PTR_NOT_NULL(session->previous_session);
    UT_PTR_NOT_NULL(session->previous_session->start_time);
    UT_BOOL_TRUE(session->previous_session->start_time != session->session.start_time);
    UT_PTR_NOT_NULL(session->previous_session->termination_time);
    UT_BOOL_TRUE(session->previous_session->termination_time != session->session.termination_time);
    UT_BOOL_TRUE(_mbs_session_public_equal(session->previous_session, &session->session));

    /* Both are freed with the session: the times must not be freed twice. */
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


/* The body of the Create request that the library builds for a session, as JSON (the caller deletes it). */
static cJSON *__create_request_json(_priv_mbs_session_t *session)
{
    ogs_sbi_request_t *req = _nmbsmf_mbs_session_build_create((void*)session, NULL);
    if (!req) return NULL;
    cJSON *json = cJSON_Parse(req->http.content);
    ogs_sbi_request_free(req);
    return json;
}

static cJSON *__create_request_mbs_session(cJSON *json)
{
    return json ? cJSON_GetObjectItemCaseSensitive(json, "mbsSession") : NULL;
}

/*
 * Cases fbeff621123b, b3c22b396f3d, afc0b61b74df, 640952c0bc4b and 15ebac29f9da: the NR RedCap UE information of a
 * broadcast MBS session reaches the MB-SMF in the Create request, as the attribute nrRedCapUeInfo of the MBS session.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.2.1: “- NR RedCap UE information to indicate whether the broadcast MBS session is intended only for NR (e)RedCap UEs, only for UEs that are neither NR RedCap UEs nor NR eRedCap UEs, or for any kind of UEs.”
 */
static bool test_create_request_nr_red_cap_ue_info(unit_test_ctx *ctx)
{
    static const struct {
        mb_smf_sc_nr_red_cap_ue_info_e info;
        const char *wire;
    } cases[] = {
        { MBS_SESSION_NR_RED_CAP_UE_INFO_REDCAP_ONLY, "NR_REDCAP_UE_ONLY" },
        { MBS_SESSION_NR_RED_CAP_UE_INFO_BOTH, "BOTH_NR_REDCAP_UE_AND_NON_REDCAP_UE" },
        { MBS_SESSION_NR_RED_CAP_UE_INFO_NON_REDCAP_ONLY, "NON_REDCAP_UE_ONLY" },
    };
    size_t i;

    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); i++) {
        _priv_mbs_session_t *session = _mbs_session_new();
        session->session.service_type = MBS_SERVICE_TYPE_BROADCAST;
        session->session.nr_red_cap_ue_info = cases[i].info;

        cJSON *json = __create_request_json(session);
        cJSON *mbs_session = __create_request_mbs_session(json);
        UT_PTR_NOT_NULL(mbs_session);
        cJSON *info = cJSON_GetObjectItemCaseSensitive(mbs_session, "nrRedCapUeInfo");
        UT_PTR_NOT_NULL(info);
        UT_BOOL_TRUE(cJSON_IsString(info));
        UT_STR_EQUAL(info->valuestring, cases[i].wire);
        cJSON_Delete(json);
        _mbs_session_delete(session);
    }

    /* none given: none sent */
    _priv_mbs_session_t *session = _mbs_session_new();
    session->session.service_type = MBS_SERVICE_TYPE_BROADCAST;
    cJSON *json = __create_request_json(session);
    UT_PTR_NOT_NULL(__create_request_mbs_session(json));
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(__create_request_mbs_session(json), "nrRedCapUeInfo"));
    cJSON_Delete(json);
    _mbs_session_delete(session);
    return true;
}

/*
 * The NR RedCap UE information and the Associated Session ID are listed for a broadcast MBS session only: a multicast
 * session does not carry them, whatever the application set.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.2.1: “- Associated Session ID to enable NG-RAN to identify multiple MBS sessions delivering the same content when an AF creates multiple broadcast MBS Sessions via different Core Networks in network sharing scenarios;”
 */
static bool test_create_request_broadcast_only_attributes(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.nr_red_cap_ue_info = MBS_SESSION_NR_RED_CAP_UE_INFO_REDCAP_ONLY;
    session->session.associated_session_id = _associated_session_id_new();
    session->session.associated_session_id->string = ogs_strdup("mocn-session-7");

    cJSON *json = __create_request_json(session);
    cJSON *mbs_session = __create_request_mbs_session(json);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(mbs_session, "nrRedCapUeInfo"));
    UT_PTR_NULL(cJSON_GetObjectItemCaseSensitive(mbs_session, "associatedSessionId"));
    cJSON_Delete(json);

    /* the same session as a broadcast one carries both */
    session->session.service_type = MBS_SERVICE_TYPE_BROADCAST;
    json = __create_request_json(session);
    mbs_session = __create_request_mbs_session(json);
    UT_PTR_NOT_NULL(mbs_session);
    UT_PTR_NOT_NULL(cJSON_GetObjectItemCaseSensitive(mbs_session, "nrRedCapUeInfo"));
    UT_PTR_NOT_NULL(cJSON_GetObjectItemCaseSensitive(mbs_session, "associatedSessionId"));
    cJSON_Delete(json);

    _mbs_session_delete(session);
    return true;
}

/*
 * A consumer that supports optional features of the API says so in the Create request: this library supports MOCNS
 * (feature 1) and REDCAP (feature 2), so the attribute holds 3.
 * Basis: TS 29.532 V19.3.0 clause 6.2.6.2.2: “This IE shall be present if at least one optional feature defined in clause 6.2.8 is supported.”
 * Basis: TS 29.532 V19.3.0 clause 6.2.8: “2 | REDCAP | REDuced CAPability”
 */
static bool test_create_request_supported_features(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    session->session.service_type = MBS_SERVICE_TYPE_BROADCAST;

    cJSON *json = __create_request_json(session);
    UT_PTR_NOT_NULL(json);
    cJSON *supp = cJSON_GetObjectItemCaseSensitive(json, "supportedFeatures");
    UT_PTR_NOT_NULL(supp);
    UT_BOOL_TRUE(cJSON_IsString(supp));
    UT_STR_EQUAL(supp->valuestring, "3");
    cJSON_Delete(json);
    _mbs_session_delete(session);
    return true;
}

/*
 * The features that the MB-SMF confirms in the Create response are kept: they decide what the library may use for the
 * rest of the session.
 * Basis: TS 29.500 V19.7.1 clause 6.6.2: “Such attributes or enumerated values shall only be sent and such procedures shall only be applied if the corresponding feature is supported.”
 */
static bool test_create_response_supported_features(unit_test_ctx *ctx)
{
    static const struct {
        const char *json;
        uint32_t want;
    } cases[] = {
        { "{\"mbsSession\":{" UT_RSP_SSM ",\"serviceType\":\"BROADCAST\"},\"supportedFeatures\":\"2\"}", MB_SMF_SC_FEATURE_REDCAP },
        { "{\"mbsSession\":{" UT_RSP_SSM ",\"serviceType\":\"BROADCAST\"},\"supportedFeatures\":\"3\"}",
          MB_SMF_SC_FEATURE_MOCNS | MB_SMF_SC_FEATURE_REDCAP },
        /* a bit that this consumer does not have is not kept */
        { "{\"mbsSession\":{" UT_RSP_SSM ",\"serviceType\":\"BROADCAST\"},\"supportedFeatures\":\"7\"}",
          MB_SMF_SC_FEATURE_MOCNS | MB_SMF_SC_FEATURE_REDCAP },
        /* none confirmed */
        { "{\"mbsSession\":{" UT_RSP_SSM ",\"serviceType\":\"BROADCAST\"}}", 0 },
    };
    size_t i;

    for (i = 0; i < sizeof(cases)/sizeof(cases[0]); i++) {
        _priv_mbs_session_t *session = _mbs_session_new();
        session->session.service_type = MBS_SERVICE_TYPE_BROADCAST;
        session->session.tmgi_req = false;
        ogs_sbi_message_t *message = __create_response(cases[i].json);
        UT_PTR_NOT_NULL(message->CreateRspData);

        UT_INT_EQUAL(_nmbsmf_mbs_session_parse(message, session), OGS_OK);
        UT_INT_EQUAL(session->session.supported_features, cases[i].want);
        UT_PTR_NOT_NULL(session->previous_session);
        UT_INT_EQUAL(session->previous_session->supported_features, cases[i].want);

        __free_response(message);
        _mbs_session_delete(session);
    }
    return true;
}

/* The patches of an Update from a to b, as (operation, path, value) strings; the caller frees the list with __free_patches(). */
static void __free_patches(ogs_list_t *patches)
{
    if (!patches) return;
    _json_patch_t *next, *patch;
    ogs_list_for_each_safe(patches, next, patch) {
        ogs_list_remove(patches, patch);
        OpenAPI_patch_item_free(patch->item);
        ogs_free(patch);
    }
    ogs_free(patches);
}

/*
 * Case f2dcfda99bf8 (the Nmbsmf side of it): the NR RedCap UE information of a broadcast session may be modified, and
 * the Update carries it as a replacement of nrRedCapUeInfo, as an addition where there was none, as a removal where
 * it is taken away. Only a feature that the MB-SMF confirmed is used.
 * Basis: TS 29.532 V19.3.0 clause 5.3.2.3.1: “- NR RedCap UE information to indicate whether the broadcast MBS session is intended only for NR (e)RedCap UEs, only for UEs that are neither NR RedCap UEs nor NR eRedCap UEs, or for any kind of UEs.”
 */
static bool test_update_nr_red_cap_ue_info(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_session_t a = { .service_type = MBS_SERVICE_TYPE_BROADCAST, .supported_features = MB_SMF_SC_FEATURE_REDCAP };
    mb_smf_sc_mbs_session_t b = a;

    /* nothing changed: nothing to send */
    UT_BOOL_TRUE(_mbs_session_public_equal(&a, &b));
    ogs_list_t *patches = _mbs_session_public_patch_list(&a, &b);
    UT_PTR_NULL(patches);

    /* given where there was none: add */
    b.nr_red_cap_ue_info = MBS_SESSION_NR_RED_CAP_UE_INFO_NON_REDCAP_ONLY;
    UT_BOOL_FALSE(_mbs_session_public_equal(&a, &b));
    patches = _mbs_session_public_patch_list(&a, &b);
    UT_PTR_NOT_NULL(patches);
    UT_SIZE_T_EQUAL(ogs_list_count(patches), 1);
    _json_patch_t *patch = ogs_list_first(patches);
    UT_ENUM_EQUAL(patch->item->op, OpenAPI_patch_operation_add);
    UT_STR_EQUAL(patch->item->path, "/nrRedCapUeInfo");
    UT_PTR_NOT_NULL(patch->item->value);
    UT_BOOL_TRUE(cJSON_IsString(patch->item->value->json));
    UT_STR_EQUAL(patch->item->value->json->valuestring, "NON_REDCAP_UE_ONLY");
    __free_patches(patches);

    /* changed: replace */
    a.nr_red_cap_ue_info = MBS_SESSION_NR_RED_CAP_UE_INFO_NON_REDCAP_ONLY;
    b.nr_red_cap_ue_info = MBS_SESSION_NR_RED_CAP_UE_INFO_BOTH;
    patches = _mbs_session_public_patch_list(&a, &b);
    UT_PTR_NOT_NULL(patches);
    UT_SIZE_T_EQUAL(ogs_list_count(patches), 1);
    patch = ogs_list_first(patches);
    UT_ENUM_EQUAL(patch->item->op, OpenAPI_patch_operation_replace);
    UT_STR_EQUAL(patch->item->path, "/nrRedCapUeInfo");
    UT_STR_EQUAL(patch->item->value->json->valuestring, "BOTH_NR_REDCAP_UE_AND_NON_REDCAP_UE");
    __free_patches(patches);

    /* taken away: remove */
    b.nr_red_cap_ue_info = MBS_SESSION_NR_RED_CAP_UE_INFO_NONE;
    patches = _mbs_session_public_patch_list(&a, &b);
    UT_PTR_NOT_NULL(patches);
    UT_SIZE_T_EQUAL(ogs_list_count(patches), 1);
    patch = ogs_list_first(patches);
    UT_ENUM_EQUAL(patch->item->op, OpenAPI_patch_operation__remove);
    UT_STR_EQUAL(patch->item->path, "/nrRedCapUeInfo");
    __free_patches(patches);

    return true;
}

/*
 * Without the confirmation of the REDCAP feature by the MB-SMF the Update does not carry the attribute, and a change of
 * it is no change of the session to push; nor does a multicast session have one to update.
 * Basis: TS 29.500 V19.7.1 clause 6.6.2: “Such attributes or enumerated values shall only be sent and such procedures shall only be applied if the corresponding feature is supported.”
 */
static bool test_update_nr_red_cap_ue_info_needs_the_feature(unit_test_ctx *ctx)
{
    mb_smf_sc_mbs_session_t a = { .service_type = MBS_SERVICE_TYPE_BROADCAST, .supported_features = MB_SMF_SC_FEATURE_MOCNS };
    mb_smf_sc_mbs_session_t b = a;
    b.nr_red_cap_ue_info = MBS_SESSION_NR_RED_CAP_UE_INFO_REDCAP_ONLY;

    UT_BOOL_TRUE(_mbs_session_public_equal(&a, &b));
    UT_PTR_NULL(_mbs_session_public_patch_list(&a, &b));

    /* confirmed, but not a broadcast session */
    a.service_type = b.service_type = MBS_SERVICE_TYPE_MULTICAST;
    a.supported_features = b.supported_features = MB_SMF_SC_FEATURE_REDCAP;
    UT_PTR_NULL(_mbs_session_public_patch_list(&a, &b));
    return true;
}

/* What the library holds in memory: a TMGI that the library has to free must not stay behind. */
static int __blocks_in_use(void)
{
    return (int)talloc_total_blocks(__ogs_talloc_core);
}

/* An MBS Session in the context of the library, which holds a TMGI that the MB-SMF allocated (UT_DEALLOC_SERVICE_ID). */
#define UT_DEALLOC_SERVICE_ID "000042"

static int __tmgi_results[4];
static size_t __num_tmgi_results = 0;

static void __tmgi_result(mb_smf_sc_tmgi_t *tmgi, int result, const OpenAPI_problem_details_t *problem_details, void *data)
{
    (void)tmgi;
    (void)problem_details;
    (void)data;
    if (__num_tmgi_results < sizeof(__tmgi_results)/sizeof(__tmgi_results[0])) __tmgi_results[__num_tmgi_results++] = result;
}

/* library_owned: the TMGI came with the Create response of the session (tmgi_req), else the application made it. */
static _priv_mbs_session_t *__new_session_with_tmgi(bool library_owned, bool deallocate_tmgi, _priv_tmgi_t **tmgi_out)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    _priv_tmgi_t *tmgi = _tmgi_create(library_owned ? NULL : __tmgi_result, NULL);

    session->session.service_type = MBS_SERVICE_TYPE_BROADCAST;
    session->session.tmgi_req = library_owned;
    session->session.deallocate_tmgi_on_delete = deallocate_tmgi;
    session->sbi_object = _ref_count_sbi_object_new();
    _tmgi_set_mbs_service_id(tmgi, UT_DEALLOC_SERVICE_ID);
    _tmgi_set_plmn(tmgi, 262, 1);
    if (library_owned) _tmgi_replace_sbi_object(tmgi, session->sbi_object);
    session->session.tmgi = _priv_tmgi_to_public(tmgi);
    _context_add_mbs_session(session);

    __num_tmgi_results = 0;
    ut_sent_clear();
    if (tmgi_out) *tmgi_out = tmgi;
    return session;
}

/* The MB-SMF has released the session: the answer to the DELETE of it. */
static void __session_released(_priv_mbs_session_t *session, int status)
{
    ogs_sbi_message_t message = {};
    ogs_sbi_response_t response = {};
    message.res_status = status;
    response.status = status;
    _nmbsmf_mbs_session_delete_response(session, &message, &response);
}

/* The one TMGI that the DELETE request names, as an MBS Service ID ("" if it is not a list of one TMGI). */
static const char *__deallocated_service_id(const ogs_sbi_request_t *request, char *buf, size_t len)
{
    const char *list = request->http.params ? ogs_hash_get(request->http.params, OGS_SBI_PARAM_TMGI_LIST, OGS_HASH_KEY_STRING) : NULL;
    cJSON *json = list ? cJSON_Parse(list) : NULL;
    cJSON *item = (json && cJSON_IsArray(json) && cJSON_GetArraySize(json) == 1) ? cJSON_GetArrayItem(json, 0) : NULL;
    cJSON *id = item ? cJSON_GetObjectItemCaseSensitive(item, "mbsServiceId") : NULL;

    buf[0] = '\0';
    if (id && cJSON_IsString(id)) snprintf(buf, len, "%s", id->valuestring);
    if (json) cJSON_Delete(json);
    return buf;
}

/* The MB-SMF's 204 to the DELETE on /tmgi */
static void __tmgi_deallocated(int status)
{
    ogs_sbi_xact_t xact = { .request = (ogs_sbi_request_t*)ut_sent_request(0) };
    ogs_sbi_message_t message = { .res_status = status };
    _nmbsmf_tmgi_deallocated(&xact, &message);
}

/*
 * Cases ca479c49e90c and 4baa58b7fa24 and eadbc17d2901: when the MB-SMF has released an MBS Session, the TMGI of it can be de-allocated
 * at the MB-SMF; the library does so for a session that asks for it, with a DELETE on the TMGI collection that names the
 * TMGI of the session. The TMGI was handed over by the session, and goes with the answer.
 * Basis: TS 23.247 V19.3.0 clause 7.1.1.4: “This procedure may also include TMGI de-allocation.”
 * Basis: TS 23.247 V19.3.0 clause 4.3: “Multicast Session Deletion: All information about the Multicast MBS session is removed from the 5GC, and the TMGI for the Multicast MBS session (if allocated during Multicast Session Configuration) is deallocated, see clause 7.1.1.4 or 7.1.1.5.”
 * Basis: TS 29.532 V19.3.0 clause 5.2.2.3.1: “The NF Service Consumer shall send a DELETE request to the resource representing the TMGIs collection.”
 */
static bool test_session_release_deallocates_tmgi(unit_test_ctx *ctx)
{
    _priv_tmgi_t *tmgi = NULL;
    char id[32];
    int blocks_before = __blocks_in_use();
    _priv_mbs_session_t *session = __new_session_with_tmgi(true, true, &tmgi);

    __session_released(session, 204);

    UT_INT_EQUAL(ut_sent_count(), 1);
    UT_INT_EQUAL(ut_sent_service(0), OpenAPI_service_name_nmbsmf_tmgi);
    UT_STR_EQUAL(ut_sent_request(0)->h.method, OGS_SBI_HTTP_METHOD_DELETE);
    UT_STR_EQUAL(ut_sent_request(0)->h.resource.component[0], OGS_SBI_RESOURCE_NAME_TMGI);
    UT_STR_EQUAL(__deallocated_service_id(ut_sent_request(0), id, sizeof(id)), UT_DEALLOC_SERVICE_ID);

    /* the session is gone from the library, its TMGI waits for the answer */
    UT_BOOL_TRUE(ogs_list_empty(_context_mbs_sessions()));
    UT_BOOL_FALSE(ogs_list_empty(_context_tmgis()));

    __tmgi_deallocated(204);
    UT_BOOL_TRUE(ogs_list_empty(_context_tmgis()));

    ut_sent_clear();
    UT_INT_EQUAL(__blocks_in_use(), blocks_before); /* the TMGI has been freed with the answer */
    return true;
}

/* A session that does not ask for it leaves the TMGI alone: it may be in use for other sessions of the service. */
static bool test_session_release_keeps_tmgi_unless_asked(unit_test_ctx *ctx)
{
    int blocks_before = __blocks_in_use();
    _priv_mbs_session_t *session = __new_session_with_tmgi(true, false, NULL);

    __session_released(session, 204);

    UT_INT_EQUAL(ut_sent_count(), 0);
    UT_BOOL_TRUE(ogs_list_empty(_context_mbs_sessions()));
    UT_BOOL_TRUE(ogs_list_empty(_context_tmgis())); /* freed with the session that owned it */
    UT_INT_EQUAL(__blocks_in_use(), blocks_before);

    /* nothing to de-allocate where the session has no TMGI */
    session = _mbs_session_new();
    session->session.deallocate_tmgi_on_delete = true;
    _context_add_mbs_session(session);
    __session_released(session, 204);
    UT_INT_EQUAL(ut_sent_count(), 0);

    ut_sent_clear();
    return true;
}

/* A session that the MB-SMF did not release is still there: its TMGI is not de-allocated. */
static bool test_session_release_refused_keeps_tmgi(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session_with_tmgi(true, true, NULL);

    __session_released(session, 500);

    UT_INT_EQUAL(ut_sent_count(), 0);

    ut_sent_clear();
    return true;
}

/* A TMGI that the application made is the application's: the library asks for its de-allocation, and reports the answer to
 * the callback of the TMGI, but it does not free it. */
static bool test_session_release_deallocates_application_tmgi(unit_test_ctx *ctx)
{
    _priv_tmgi_t *tmgi = NULL;
    char id[32];
    int blocks_before = __blocks_in_use();
    _priv_mbs_session_t *session = __new_session_with_tmgi(false, true, &tmgi);

    __session_released(session, 204);

    UT_INT_EQUAL(ut_sent_count(), 1);
    UT_STR_EQUAL(ut_sent_request(0)->h.method, OGS_SBI_HTTP_METHOD_DELETE);
    UT_STR_EQUAL(__deallocated_service_id(ut_sent_request(0), id, sizeof(id)), UT_DEALLOC_SERVICE_ID);
    UT_INT_EQUAL(__num_tmgi_results, 0);

    __tmgi_deallocated(204);
    UT_INT_EQUAL(__num_tmgi_results, 1);
    UT_INT_EQUAL(__tmgi_results[0], OGS_DONE);
    UT_BOOL_TRUE(ogs_list_empty(_context_tmgis()));

    /* still ours to free */
    UT_STR_EQUAL(tmgi->tmgi.mbs_service_id, UT_DEALLOC_SERVICE_ID);
    UT_BOOL_TRUE(__blocks_in_use() > blocks_before);
    _tmgi_free(tmgi);

    ut_sent_clear();
    UT_INT_EQUAL(__blocks_in_use(), blocks_before);
    return true;
}

static const unit_test_t test_create_request_nr_red_cap_ue_info_desc = {
    .name = "nmbsmf-mbs-session: the NR RedCap UE information of a broadcast session is sent in the Create request",
    .fn = test_create_request_nr_red_cap_ue_info
};

static const unit_test_t test_create_request_broadcast_only_attributes_desc = {
    .name = "nmbsmf-mbs-session: the NR RedCap UE information and the Associated Session ID are those of a broadcast session",
    .fn = test_create_request_broadcast_only_attributes
};

static const unit_test_t test_create_request_supported_features_desc = {
    .name = "nmbsmf-mbs-session: the Create request declares the features MOCNS and REDCAP",
    .fn = test_create_request_supported_features
};

static const unit_test_t test_create_response_supported_features_desc = {
    .name = "nmbsmf-mbs-session: the features that the Create response confirms are kept",
    .fn = test_create_response_supported_features
};

static const unit_test_t test_update_nr_red_cap_ue_info_desc = {
    .name = "nmbsmf-mbs-session: an Update adds, replaces or removes the NR RedCap UE information",
    .fn = test_update_nr_red_cap_ue_info
};

static const unit_test_t test_update_nr_red_cap_ue_info_needs_the_feature_desc = {
    .name = "nmbsmf-mbs-session: an Update carries the NR RedCap UE information only where the MB-SMF confirmed REDCAP",
    .fn = test_update_nr_red_cap_ue_info_needs_the_feature
};

static const unit_test_t test_session_release_deallocates_tmgi_desc = {
    .name = "nmbsmf-mbs-session: the TMGI of a released MBS Session is de-allocated when the session asks for it [eadbc17d2901]",
    .fn = test_session_release_deallocates_tmgi
};

static const unit_test_t test_session_release_keeps_tmgi_unless_asked_desc = {
    .name = "nmbsmf-mbs-session: the TMGI of a released MBS Session is left alone unless the session asks for it",
    .fn = test_session_release_keeps_tmgi_unless_asked
};

static const unit_test_t test_session_release_refused_keeps_tmgi_desc = {
    .name = "nmbsmf-mbs-session: no TMGI is de-allocated for an MBS Session that the MB-SMF did not release",
    .fn = test_session_release_refused_keeps_tmgi
};

static const unit_test_t test_session_release_deallocates_application_tmgi_desc = {
    .name = "nmbsmf-mbs-session: a TMGI of the application is de-allocated but not freed by the library",
    .fn = test_session_release_deallocates_application_tmgi
};

static const unit_test_t test_session_copy_holds_start_and_termination_time_desc = {
    .name = "nmbsmf-mbs-session: the copy of a session holds its own start time and termination time",
    .fn = test_session_copy_holds_start_and_termination_time
};

static const unit_test_t test_create_response_keeps_start_and_termination_time_desc = {
    .name = "nmbsmf-mbs-session: the session kept after the answer to a Create holds its own start time and termination time",
    .fn = test_create_response_keeps_start_and_termination_time
};

__attribute__ ((constructor))
static void _init_session_nmbsmf_tests()
{
    register_unit_test(&test_create_response_area_session_id_desc);
    register_unit_test(&test_create_response_without_area_session_id_desc);
    register_unit_test(&test_create_response_not_location_dependent_desc);
    register_unit_test(&test_create_request_nr_red_cap_ue_info_desc);
    register_unit_test(&test_create_request_broadcast_only_attributes_desc);
    register_unit_test(&test_create_request_supported_features_desc);
    register_unit_test(&test_create_response_supported_features_desc);
    register_unit_test(&test_update_nr_red_cap_ue_info_desc);
    register_unit_test(&test_update_nr_red_cap_ue_info_needs_the_feature_desc);
    register_unit_test(&test_session_release_deallocates_tmgi_desc);
    register_unit_test(&test_session_release_keeps_tmgi_unless_asked_desc);
    register_unit_test(&test_session_release_refused_keeps_tmgi_desc);
    register_unit_test(&test_session_release_deallocates_application_tmgi_desc);
    register_unit_test(&test_session_copy_holds_start_and_termination_time_desc);
    register_unit_test(&test_create_response_keeps_start_and_termination_time_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
