/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The parts of a location dependent multicast MBS session, on the library sources as they are. The library models each part (a location dependent
 * component for one MBS service area) as an MBS Session of its own: its Create goes to the MB-SMF that serves its area, the Area Session ID that the
 * MB-SMF returns is kept with it, and the later requests of the part carry its own Area Session ID or address its own resource.
 * Basis: 3GPP TS 23.247 V19.3.0, clause 7.2.4.2.0.
 * Baseline: TS 23.247 V19.3.0, TS 29.532 V19.3.0
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/create_rsp_data.h"

#include "context.h"
#include "mbs-service-area.h"
#include "tai.h"
#include "priv_mbs-session.h"
#include "priv_mbs-service-area.h"
#include "priv_mbs-status-subscription.h"
#include "nmbsmf-mbs-session-build.h"
#include "nmbsmf-mbs-session-handle.h"

#include "real-session-seams.h"
#include "unit-test.h"

#define UT_LOCATION_A "http://127.0.0.10:7777/nmbsmf-mbssession/v1/mbs-sessions/3f1c"
#define UT_LOCATION_B "http://127.0.0.11:7777/nmbsmf-mbssession/v1/mbs-sessions/9d2e"
#define UT_RSP_SSM \
    "\"mbsSessionId\":{\"ssm\":{\"sourceIpAddr\":{\"ipv4Addr\":\"10.0.0.1\"},\"destIpAddr\":{\"ipv4Addr\":\"232.1.1.1\"}}}"

/* A part of a location dependent multicast session, for the MBS service area that is the TAI with the TAC given, of PLMN 001-01 */
static _priv_mbs_session_t *__part(uint32_t tac)
{
    _priv_mbs_session_t *session = _mbs_session_new();

    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.tmgi_req = false;
    session->session.location_dependent = true;
    session->session.mbs_service_area = mb_smf_sc_mbs_service_area_new();
    ogs_list_add(&session->session.mbs_service_area->tais, mb_smf_sc_tai_new(1, 1, tac, NULL));
    return session;
}

/* The Create answer of an MB-SMF for a part: the location of the new resource and the Area Session ID that the MB-SMF allocated */
static ogs_sbi_message_t *__created(const char *location, int area_session_id)
{
    ogs_sbi_message_t *message = ogs_calloc(1, sizeof(*message));
    char *text = ogs_msprintf("{\"mbsSession\":{" UT_RSP_SSM ",\"serviceType\":\"MULTICAST\",\"locationDependent\":true,\"areaSessionId\":%d}}",
                              area_session_id);
    cJSON *json = cJSON_Parse(text);

    message->res_status = OGS_SBI_HTTP_STATUS_CREATED;
    message->http.location = ogs_strdup(location);
    message->CreateRspData = OpenAPI_create_rsp_data_parseFromJSON(json);
    cJSON_Delete(json);
    ogs_free(text);
    return message;
}

static void __free_created(ogs_sbi_message_t *message)
{
    OpenAPI_create_rsp_data_free(message->CreateRspData);
    ogs_free(message->http.location);
    ogs_free(message);
}

/* The Area Session ID that the subscription request of the part carries, -1 when it has none */
static int __subscription_area_session_id(_priv_mbs_session_t *session)
{
    _priv_mbs_status_subscription_t subsc;
    ogs_sbi_request_t *request;
    cJSON *json, *subscription, *area;
    int value = -1;

    memset(&subsc, 0, sizeof(subsc));
    subsc.flags = MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS;
    subsc.session = session;
    request = _nmbsmf_mbs_session_build_status_subscription_create((void*)session, &subsc);
    json = (request && request->http.content) ? cJSON_Parse(request->http.content) : NULL;
    subscription = json ? cJSON_GetObjectItemCaseSensitive(json, "subscription") : NULL;
    area = subscription ? cJSON_GetObjectItemCaseSensitive(subscription, "areaSessionId") : NULL;
    if (area && cJSON_IsNumber(area)) value = (int)area->valuedouble;
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    return value;
}

/* The id of the resource that the request to release the part addresses */
static bool __release_addresses(_priv_mbs_session_t *session, const char *id)
{
    ogs_sbi_request_t *request = _nmbsmf_mbs_session_build_remove((void*)session, NULL);
    bool same = request && request->h.resource.component[1] && !strcmp(request->h.resource.component[1], id);

    if (request) ogs_sbi_request_free(request);
    return same;
}

/*
 * Cases 53ce60811385 and 3ba36375a335: the MB-SMF is chosen for each MBS service area of a location dependent multicast session, one Create for each
 * part, and the Area Session ID that the MB-SMF returns for a part is kept with that part and used in the later requests of the part: the status
 * subscription carries it (also where it is 0) and the Update and the Release address the resource that the MB-SMF created for the part.
 * Basis: TS 23.247 V19.3.0 clause 7.2.4.2.0: “The AF (or NEF/MBSF if involved) selects MB-SMF for different MBS service areas.”
 * Basis: TS 23.247 V19.3.0 clause 7.2.4.2.0: “For each MBS service area, the AF creates a location dependent component of an MBS session for that service area towards the MB-SMF and provides the service area, which may be via NEF or MBSF. The MB-SMF additionally returns the Area Session ID allocated by MB-SMF in the response to a request to create a location dependent component of a Multicast MBS session, and the NEF forwards this Area Session ID to the AF. The AF provides the Area Session ID in subsequent requests related to that location dependent component of the MBS session.”
 */
static bool test_53ce60811385_3ba36375a335_parts_of_a_location_dependent_session(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *part_5 = __part(5), *part_9 = __part(9);
    ogs_sbi_nf_instance_t *saved = ogs_sbi_self()->nrf_instance;
    ogs_5gs_tai_t tai;
    ogs_sbi_message_t *answer_a, *answer_b;

    /* one Create for each part, each asking for the MB-SMF that serves the area of the part */
    ogs_sbi_self()->nrf_instance = NULL;
    ut_sent_clear();
    _mbs_session_send_create(part_5);
    _mbs_session_send_create(part_9);
    ogs_sbi_self()->nrf_instance = saved;
    UT_SIZE_T_EQUAL(ut_sent_count(), 2);
    UT_BOOL_TRUE(ut_sent_discovery_tai(0, &tai));
    UT_INT_EQUAL(tai.tac.v, 5);
    UT_BOOL_TRUE(ut_sent_discovery_tai(1, &tai));
    UT_INT_EQUAL(tai.tac.v, 9);
    ut_sent_clear();

    /* each MB-SMF allocated an Area Session ID for its part (0 is one) and created a resource for it */
    answer_a = __created(UT_LOCATION_A, 0);
    answer_b = __created(UT_LOCATION_B, 7);
    UT_PTR_NOT_NULL(answer_a->CreateRspData);
    UT_PTR_NOT_NULL(answer_b->CreateRspData);
    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(answer_a, part_5), OGS_OK);
    UT_INT_EQUAL(_nmbsmf_mbs_session_parse(answer_b, part_9), OGS_OK);

    UT_PTR_NOT_NULL(part_5->session.area_session_id);
    UT_PTR_NOT_NULL(part_9->session.area_session_id);
    UT_INT_EQUAL(*part_5->session.area_session_id, 0);
    UT_INT_EQUAL(*part_9->session.area_session_id, 7);

    /* the later requests of each part are its own */
    UT_INT_EQUAL(__subscription_area_session_id(part_5), 0);
    UT_INT_EQUAL(__subscription_area_session_id(part_9), 7);
    UT_BOOL_TRUE(__release_addresses(part_5, "3f1c"));
    UT_BOOL_TRUE(__release_addresses(part_9, "9d2e"));

    __free_created(answer_a);
    __free_created(answer_b);
    _mbs_session_delete(part_5);
    _mbs_session_delete(part_9);
    return true;
}

static const unit_test_t test_53ce60811385_3ba36375a335_parts_of_a_location_dependent_session_desc = {
    .name = "location-dependent: cases 53ce60811385 3ba36375a335 each part of a location dependent session has its own MB-SMF, Area Session ID and resource",
    .fn = test_53ce60811385_3ba36375a335_parts_of_a_location_dependent_session
};

__attribute__ ((constructor))
static void _init_session_location_dependent_parts_fn()
{
    register_unit_test(&test_53ce60811385_3ba36375a335_parts_of_a_location_dependent_session_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
