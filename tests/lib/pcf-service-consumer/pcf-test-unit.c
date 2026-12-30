/*
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2026 British Broadcasting Corporation
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */

/* Open5GS includes */

#include <sys/wait.h>
#include <unistd.h>

#include "ogs-sbi.h"
#include "test-common.h"

/* Local library includes (the internals are linked into this executable, see meson.build) */
#include "pcf-service-consumer.h"
#include "pcf-client.h"
#include "pcf-client-sess.h"
#include "pcf-build.h"
#include "utils.h"
#include "pcf-evsubsc.h"
#include "pcf-qosmon.h"
#include "pcf-bdt.h"

/* Unit test includes */
#include "pcf-test-unit.h"

/*
 * The requests that the library builds and the answers that it reads, checked against TS 29.514 V19.8.0 without a core network: a request
 * is built and its content examined, an answer is made up and handed to pcf_session_process_event().
 */

static pcf_session_t *session = NULL;

static void bdt_warning_notification_f39381517850_func(abts_case *tc, void *data);
static void test_24861a204986_the_get_of_a_bdt_policy_is_a_get_on_the_individual_policy_resource_without_a_body(abts_case *tc, void *data);
static void test_ef65bdfc35ea_numofues_of_the_create_is_the_number_of_ues_of_the_request(abts_case *tc, void *data);
static void test_aa7695d70818_destimeint_of_the_create_is_the_start_and_the_stop_time_of_the_window_of_the_request(abts_case *tc, void *data);
static void test_15819e775354_volperue_of_the_create_is_the_volumes_and_the_duration_of_the_request(abts_case *tc, void *data);
static void create_ipv4_func(abts_case *tc, void *data);
static void create_ipv6_func(abts_case *tc, void *data);
static void create_answer_func(abts_case *tc, void *data);
static void create_resp_data_func(abts_case *tc, void *data);
static void subscribe_merge_func(abts_case *tc, void *data);
static void create_events_func(abts_case *tc, void *data);
static void create_features_func(abts_case *tc, void *data);
static void no_query_func(abts_case *tc, void *data);
static void update_sponsor_func(abts_case *tc, void *data);
static void update_answer_func(abts_case *tc, void *data);
static void update_request_func(abts_case *tc, void *data);
static void create_options_func(abts_case *tc, void *data);
static void af_app_id_39db383ffc68_func(abts_case *tc, void *data);
static void ipv6_pcf_func(abts_case *tc, void *data);
static void location_func(abts_case *tc, void *data);
static void create_no_features_func(abts_case *tc, void *data);
static void answer_result_func(abts_case *tc, void *data);
static void retry_after_func(abts_case *tc, void *data);
static void answer_notifications_func(abts_case *tc, void *data);
static void unsubscribe_func(abts_case *tc, void *data);
static void subscribe_details_func(abts_case *tc, void *data);
static void delete_sibling_func(abts_case *tc, void *data);
static void termination_cause_func(abts_case *tc, void *data);
static void features_gate_func(abts_case *tc, void *data);
static void companion_events_func(abts_case *tc, void *data);
static void update_without_patch_correction_func(abts_case *tc, void *data);
static void ue_identifier_func(abts_case *tc, void *data);
static void bdt_select_func(abts_case *tc, void *data);
static void bdt_release_func(abts_case *tc, void *data);
static void server_requests_func(abts_case *tc, void *data);
static void notif_url_ipv6_func(abts_case *tc, void *data);
static void qosmon_request_func(abts_case *tc, void *data);
static void qosmon_methods_func(abts_case *tc, void *data);
static void qosmon_invalid_func(abts_case *tc, void *data);
static void qosmon_gate_func(abts_case *tc, void *data);
static void qosmon_merge_func(abts_case *tc, void *data);
static void qosmon_report_func(abts_case *tc, void *data);
static void qosmon_sub_component_func(abts_case *tc, void *data);
static void update_with_pending_sibling_func(abts_case *tc, void *data);
static void update_of_pending_func(abts_case *tc, void *data);
static void notification_release_func(abts_case *tc, void *data);
static void no_answer_func(abts_case *tc, void *data);
static void subscribe_refused_func(abts_case *tc, void *data);
static void short_path_func(abts_case *tc, void *data);
static void bdt_relative_location_func(abts_case *tc, void *data);
static void odd_answers_func(abts_case *tc, void *data);
static void odd_notifications_func(abts_case *tc, void *data);
static void unusable_answer_func(abts_case *tc, void *data);
static void unusable_events_func(abts_case *tc, void *data);
static void bdt_discovery_answer_func(abts_case *tc, void *data);

int pcf_unit_initialise(void)
{
    int rv;
    ogs_sockaddr_t *pcf_address = NULL;

    rv = ogs_app_parse_local_conf("af");
    if (rv != OGS_OK) return rv;

    ogs_sbi_context_init(OpenAPI_nf_type_AF);

    rv = ogs_getaddrinfo(&pcf_address, AF_UNSPEC, "127.0.0.13", 7777, 0);
    if (rv != OGS_OK) return rv;
    session = pcf_session_new(pcf_address);
    ogs_freeaddrinfo(pcf_address);

    return session ? OGS_OK : OGS_ERROR;
}

void pcf_unit_terminate(void)
{
    if (session) pcf_session_free(session);
    session = NULL;
    pcf_service_consumer_final();
    ogs_sbi_context_final();
}

abts_suite *test_pcf_unit(abts_suite *suite)
{
    suite = ADD_SUITE(suite)

    /* first: the notification URI of a BDT policy is on the first SBI server of the application, which this test starts */
    abts_run_test(suite, bdt_warning_notification_f39381517850_func, NULL);
    abts_run_test(suite, test_24861a204986_the_get_of_a_bdt_policy_is_a_get_on_the_individual_policy_resource_without_a_body, NULL);
    abts_run_test(suite, test_ef65bdfc35ea_numofues_of_the_create_is_the_number_of_ues_of_the_request, NULL);
    abts_run_test(suite, test_aa7695d70818_destimeint_of_the_create_is_the_start_and_the_stop_time_of_the_window_of_the_request, NULL);
    abts_run_test(suite, test_15819e775354_volperue_of_the_create_is_the_volumes_and_the_duration_of_the_request, NULL);
    abts_run_test(suite, create_ipv4_func, NULL);
    abts_run_test(suite, create_ipv6_func, NULL);
    abts_run_test(suite, create_answer_func, NULL);
    abts_run_test(suite, create_resp_data_func, NULL);
    abts_run_test(suite, subscribe_merge_func, NULL);
    abts_run_test(suite, create_events_func, NULL);
    abts_run_test(suite, create_features_func, NULL);
    abts_run_test(suite, update_request_func, NULL);
    abts_run_test(suite, no_query_func, NULL);
    abts_run_test(suite, update_sponsor_func, NULL);
    abts_run_test(suite, update_answer_func, NULL);
    abts_run_test(suite, create_options_func, NULL);
    abts_run_test(suite, af_app_id_39db383ffc68_func, NULL);
    abts_run_test(suite, ipv6_pcf_func, NULL);
    abts_run_test(suite, location_func, NULL);
    abts_run_test(suite, create_no_features_func, NULL);
    abts_run_test(suite, answer_result_func, NULL);
    abts_run_test(suite, retry_after_func, NULL);
    abts_run_test(suite, answer_notifications_func, NULL);
    abts_run_test(suite, unsubscribe_func, NULL);
    abts_run_test(suite, subscribe_details_func, NULL);
    abts_run_test(suite, delete_sibling_func, NULL);
    abts_run_test(suite, termination_cause_func, NULL);
    abts_run_test(suite, features_gate_func, NULL);
    abts_run_test(suite, companion_events_func, NULL);
    abts_run_test(suite, update_without_patch_correction_func, NULL);
    abts_run_test(suite, ue_identifier_func, NULL);
    abts_run_test(suite, bdt_select_func, NULL);
    abts_run_test(suite, bdt_release_func, NULL);
    abts_run_test(suite, server_requests_func, NULL);
    abts_run_test(suite, notif_url_ipv6_func, NULL);
    abts_run_test(suite, qosmon_request_func, NULL);
    abts_run_test(suite, qosmon_methods_func, NULL);
    abts_run_test(suite, qosmon_invalid_func, NULL);
    abts_run_test(suite, qosmon_gate_func, NULL);
    abts_run_test(suite, qosmon_merge_func, NULL);
    abts_run_test(suite, qosmon_report_func, NULL);
    abts_run_test(suite, qosmon_sub_component_func, NULL);
    abts_run_test(suite, update_with_pending_sibling_func, NULL);
    abts_run_test(suite, update_of_pending_func, NULL);
    abts_run_test(suite, notification_release_func, NULL);
    abts_run_test(suite, no_answer_func, NULL);
    abts_run_test(suite, subscribe_refused_func, NULL);
    abts_run_test(suite, short_path_func, NULL);
    abts_run_test(suite, bdt_relative_location_func, NULL);
    abts_run_test(suite, odd_answers_func, NULL);
    abts_run_test(suite, odd_notifications_func, NULL);
    abts_run_test(suite, unusable_answer_func, NULL);
    abts_run_test(suite, unusable_events_func, NULL);
    abts_run_test(suite, bdt_discovery_answer_func, NULL);

    return suite;
}

static bool notification_callback(pcf_app_session_t *app_session, const OpenAPI_events_notification_t *notifications, void *user_data)
{
    return true;
}

/* An application session for the UE address, as pcf_session_create_app_session() makes it, without the notification server */
static pcf_app_session_t *app_session_new_on(pcf_session_t *pcf_session, const char *address, int events)
{
    ue_network_identifier_t ue;
    ogs_sockaddr_t *ue_address = NULL;
    pcf_app_session_t *sess;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue_address, AF_UNSPEC, address, 0, 0));
    memset(&ue, 0, sizeof(ue));
    ue.address = ue_address;
    sess = _pcf_app_session_new(pcf_session, &ue, events, notification_callback, NULL, NULL, NULL);
    ogs_freeaddrinfo(ue_address);
    ogs_assert(sess);
    sess->notif_url = ogs_strdup("http://127.0.0.1:9999/npcf-policyauthorization/v1/app-session-instance/1");
    return sess;
}

static pcf_app_session_t *app_session_new(const char *address, int events)
{
    return app_session_new_on(session, address, events);
}

/* The JSON of the content of a request; the caller releases it */
static cJSON *content_of(abts_case *tc, ogs_sbi_request_t *request)
{
    cJSON *json = NULL;

    ABTS_PTR_NOTNULL(tc, request);
    if (!request) return NULL;
    ABTS_PTR_NOTNULL(tc, request->http.content);
    if (request->http.content) json = cJSON_Parse(request->http.content);
    ABTS_PTR_NOTNULL(tc, json);
    return json;
}

static const char *string_of(cJSON *object, const char *key)
{
    cJSON *item = cJSON_GetObjectItemCaseSensitive(object, key);

    return cJSON_IsString(item) ? item->valuestring : NULL;
}

static void create_ipv4_func(abts_case *tc, void *data)
{
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);
    pcf_app_session_options_t options;
    ogs_sbi_request_t *request;
    cJSON *json, *req_data;

    memset(&options, 0, sizeof(options));
    options.events = PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF;
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    json = content_of(tc, request);
    req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
    ABTS_PTR_NOTNULL(tc, req_data);
    if (req_data) {
        /* TS 29.514 V19.8.0 clause 4.2.2.2: the address of the UE, and the URI for the termination requests of the PCF */
        ABTS_STR_EQUAL(tc, "10.45.0.2", string_of(req_data, "ueIpv4") ? string_of(req_data, "ueIpv4") : "");
        ABTS_PTR_NOTNULL(tc, string_of(req_data, "notifUri"));
        ABTS_PTR_NOTNULL(tc, string_of(req_data, "suppFeat"));
    }
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    _pcf_app_session_free(sess);
}

static void create_ipv6_func(abts_case *tc, void *data)
{
    pcf_app_session_t *sess = app_session_new("2001:db8:cafe::2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);
    pcf_app_session_options_t options;
    ogs_sbi_request_t *request;
    cJSON *json, *req_data;

    memset(&options, 0, sizeof(options));
    options.events = PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF;
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    json = content_of(tc, request);
    req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
    ABTS_PTR_NOTNULL(tc, req_data);
    if (req_data) {
        /* TS 29.514 V19.8.0 clause 4.2.2.2: for an IP type PDU session the IPv6 address of the UE is in ueIpv6, and only one address is given */
        ABTS_STR_EQUAL(tc, "2001:db8:cafe::2", string_of(req_data, "ueIpv6") ? string_of(req_data, "ueIpv6") : "");
        ABTS_TRUE(tc, cJSON_GetObjectItemCaseSensitive(req_data, "ueIpv4") == NULL);
    }
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    _pcf_app_session_free(sess);
}

/* The answer of the PCF to a request, as the client of the library hands it over; retry_after is the value of a Retry-After header field, or NULL */
static void answer_with(abts_case *tc, pcf_app_session_t *sess, const char *method, const char *path, int status, const char *location,
                        const char *content, const char *retry_after)
{
    ogs_event_t *e = ogs_event_new(OGS_EVENT_SBI_CLIENT);
    ogs_sbi_response_t *response = ogs_sbi_response_new();

    ogs_assert(e && response);
    response->status = status;
    response->h.method = ogs_strdup(method);
    response->h.uri = ogs_msprintf("http://127.0.0.13:7777/npcf-policyauthorization/v1/%s", path);
    if (location) ogs_sbi_header_set(response->http.headers, OGS_SBI_LOCATION, location);
    if (retry_after) ogs_sbi_header_set(response->http.headers, "Retry-After", retry_after);
    if (content) {
        response->http.content = ogs_strdup(content);
        response->http.content_length = strlen(content);
        ogs_sbi_header_set(response->http.headers, OGS_SBI_CONTENT_TYPE, status >= 300 ? OGS_SBI_CONTENT_PROBLEM_TYPE : OGS_SBI_CONTENT_JSON_TYPE);
    }
    e->sbi.response = response;
    e->sbi.data = sess;
    e->sbi.state = OGS_OK;
    ABTS_TRUE(tc, pcf_session_process_event(e));
    ogs_event_free(e);
}

static void answer(abts_case *tc, pcf_app_session_t *sess, const char *method, const char *path, int status, const char *location,
                   const char *content)
{
    answer_with(tc, sess, method, path, status, location, content, NULL);
}

typedef struct outcome_s {
    int calls;
    pcf_app_session_operation_t operation;
    bool success;
    int http_status;
    uint64_t features;
    char problem_cause[64];
    int retry_after;
    char redirect_location[256];
    char termination_cause[64];
    int notifications;      /* the events of the notifications that arrived, as event mask bits */
} outcome_t;

static void result_callback(pcf_app_session_t *app_session, const pcf_app_session_result_t *result, void *user_data)
{
    outcome_t *outcome = user_data;

    outcome->calls++;
    outcome->operation = result->operation;
    outcome->success = result->success;
    outcome->http_status = result->http_status;
    outcome->features = pcf_app_session_get_features(app_session);
    snprintf(outcome->problem_cause, sizeof(outcome->problem_cause), "%s", result->problem_cause ? result->problem_cause : "");
    outcome->retry_after = result->retry_after;
    snprintf(outcome->redirect_location, sizeof(outcome->redirect_location), "%s", result->redirect_location ? result->redirect_location : "");
    snprintf(outcome->termination_cause, sizeof(outcome->termination_cause), "%s", result->termination_cause ? result->termination_cause : "");
}

static bool counting_callback(pcf_app_session_t *app_session, const OpenAPI_events_notification_t *notifications, void *user_data)
{
    outcome_t *outcome = user_data;
    OpenAPI_lnode_t *node = NULL;

    OpenAPI_list_for_each(notifications->ev_notifs, node)
        outcome->notifications |= 1 << ((OpenAPI_af_event_notification_t *)node->data)->event;
    return true;
}

#define CREATED_URI "http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42"

static void create_answer_func(abts_case *tc, void *data)
{
    outcome_t outcome;
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);

    /* the PCF repeats the AppSessionContextReqData with the features that it supports (what the Open5GS PCF does) */
    memset(&outcome, 0, sizeof(outcome));
    sess->result.callback = result_callback;
    sess->result.user_data = &outcome;
    sess->operation = PCF_APP_SESSION_OP_CREATE;
    sess->policyauthorization_features = PCF_LIB_FEATURES;
    answer(tc, sess, "POST", "app-sessions", 201, CREATED_URI,
           "{\"ascReqData\":{\"notifUri\":\"http://127.0.0.1:9999/n\",\"suppFeat\":\"2\",\"ueIpv4\":\"10.45.0.2\"}}");
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_INT_EQUAL(tc, PCF_APP_SESSION_OP_CREATE, outcome.operation);
    ABTS_TRUE(tc, outcome.success);
    ABTS_INT_EQUAL(tc, 201, outcome.http_status);
    /* feature 2 only: the features that both support */
    ABTS_TRUE(tc, outcome.features == 2);
    _pcf_app_session_free(sess);
}

/* The MediaComponentRm entries of an update: media component 0 with a bit rate */
static OpenAPI_list_t *media_component_rm_new(void)
{
    OpenAPI_list_t *list = OpenAPI_list_create();
    OpenAPI_media_component_rm_t *component = ogs_calloc(1, sizeof(*component));

    ogs_assert(list && component);
    component->med_comp_n = 0;
    component->f_status = OpenAPI_flow_status_ENABLED;
    component->mar_bw_dl = ogs_sbi_bitrate_to_string(128000, OGS_SBI_BITRATE_BPS);
    component->mar_bw_ul = ogs_sbi_bitrate_to_string(128000, OGS_SBI_BITRATE_BPS);
    OpenAPI_list_add(list, OpenAPI_map_create(ogs_msprintf("%d", component->med_comp_n), component));
    return list;
}

static void update_request_func(abts_case *tc, void *data)
{
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    OpenAPI_list_t *media_component_rm = media_component_rm_new();
    ogs_sbi_request_t *request;
    const char *content_type;

    sess->pcf_app_session_id = ogs_strdup("42");
    request = pcf_policyauthorization_request_update(sess, media_component_rm);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) {
        /* TS 29.514 V19.8.0 clause 5.2.2.2: the body of the PATCH is a JSON Merge Patch */
        ABTS_STR_EQUAL(tc, OGS_SBI_HTTP_METHOD_PATCH, request->h.method);
        content_type = ogs_sbi_header_get(request->http.headers, OGS_SBI_CONTENT_TYPE);
        ABTS_STR_EQUAL(tc, OGS_SBI_CONTENT_MERGE_PATCH_TYPE, content_type ? content_type : "");
        ogs_sbi_request_free(request);
    }
    pcf_media_components_rm_free(media_component_rm);
    _pcf_app_session_free(sess);
}

/* TS 29.514 V19.8.0 tables 5.3.2.3.1-1 and 5.3.3.3.2-1: the methods that create, modify and delete take no URI query parameter */
static void no_query_func(abts_case *tc, void *data)
{
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);
    pcf_app_session_options_t options;
    OpenAPI_list_t *media_component_rm = media_component_rm_new();
    ogs_sbi_request_t *request;

    memset(&options, 0, sizeof(options));
    options.events = PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF;
    sess->pcf_app_session_id = ogs_strdup("42");

    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) {
        ABTS_INT_EQUAL(tc, 0, (int)ogs_hash_count(request->http.params));
        ogs_sbi_request_free(request);
    }
    request = pcf_policyauthorization_request_update(sess, media_component_rm);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) {
        ABTS_INT_EQUAL(tc, 0, (int)ogs_hash_count(request->http.params));
        ogs_sbi_request_free(request);
    }
    request = pcf_policyauthorization_request_delete(sess);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) {
        ABTS_INT_EQUAL(tc, 0, (int)ogs_hash_count(request->http.params));
        ogs_sbi_request_free(request);
    }
    pcf_media_components_rm_free(media_component_rm);
    _pcf_app_session_free(sess);
}

/*
 * TS 29.514 V19.8.0 clause 4.2.3.5 and RFC 7396: an update that does not speak of sponsored connectivity leaves it as it is, so it carries no
 * sponStatus (SPONSOR_DISABLED would end the sponsoring of a session that was created with SPONSOR_ENABLED).
 */
static void update_sponsor_func(abts_case *tc, void *data)
{
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    OpenAPI_list_t *media_component_rm = media_component_rm_new();
    ogs_sbi_request_t *request;
    cJSON *json, *req_data;

    sess->pcf_app_session_id = ogs_strdup("42");
    request = pcf_policyauthorization_request_update(sess, media_component_rm);
    json = content_of(tc, request);
    req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
    ABTS_PTR_NOTNULL(tc, req_data);
    if (req_data) {
        ABTS_PTR_NOTNULL(tc, cJSON_GetObjectItemCaseSensitive(req_data, "medComponents"));
        ABTS_TRUE(tc, cJSON_GetObjectItemCaseSensitive(req_data, "sponStatus") == NULL);
    }
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    pcf_media_components_rm_free(media_component_rm);
    _pcf_app_session_free(sess);
}

/* TS 29.514 V19.8.0 table 5.3.3.3.2-3: the PATCH is answered with 200 and the representation, or with 204 and none; both are success */
static void update_answer_func(abts_case *tc, void *data)
{
    static const int statuses[] = {200, 204};
    int i;

    for (i = 0; i < 2; i++) {
        outcome_t outcome;
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);

        memset(&outcome, 0, sizeof(outcome));
        sess->pcf_app_session_id = ogs_strdup("42");
        sess->result.callback = result_callback;
        sess->result.user_data = &outcome;
        sess->operation = PCF_APP_SESSION_OP_UPDATE;
        answer(tc, sess, "PATCH", "app-sessions/42", statuses[i], NULL,
               statuses[i] == 200 ? "{\"ascReqData\":{\"notifUri\":\"http://127.0.0.1:9999/n\",\"suppFeat\":\"2\"}}" : NULL);
        ABTS_INT_EQUAL(tc, 1, outcome.calls);
        ABTS_INT_EQUAL(tc, PCF_APP_SESSION_OP_UPDATE, outcome.operation);
        ABTS_TRUE(tc, outcome.success);
        ABTS_INT_EQUAL(tc, statuses[i], outcome.http_status);
        _pcf_app_session_free(sess);
    }
}

/*
 * TS 29.514 V19.8.0 clause 5.8 and table 5.6.2.2-1: the PCF gives the features in the AppSessionContextRespData (ascRespData), and the
 * AppSessionContextReqData (ascReqData) may be left out of the answer.
 */
static void create_resp_data_func(abts_case *tc, void *data)
{
    static const char *answers[] = {
        "{\"ascRespData\":{\"suppFeat\":\"2\"}}",
        /* what the answer says in ascRespData decides, not what ascReqData repeats */
        "{\"ascReqData\":{\"notifUri\":\"http://127.0.0.1:9999/n\",\"suppFeat\":\"3\"},\"ascRespData\":{\"suppFeat\":\"2\"}}"
    };
    int i;

    for (i = 0; i < 2; i++) {
        outcome_t outcome;
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);

        memset(&outcome, 0, sizeof(outcome));
        sess->result.callback = result_callback;
        sess->result.user_data = &outcome;
        sess->operation = PCF_APP_SESSION_OP_CREATE;
        sess->policyauthorization_features = PCF_LIB_FEATURES | 1;
        answer(tc, sess, "POST", "app-sessions", 201, CREATED_URI, answers[i]);
        ABTS_INT_EQUAL(tc, 1, outcome.calls);
        ABTS_TRUE(tc, outcome.success);
        ABTS_TRUE(tc, outcome.features == 2);
        if (outcome.success) _pcf_app_session_free(sess);
    }
}

/* The events of a subscription (EventsSubscReqData) with the default notification method; the caller releases it with subsc_free() */
static OpenAPI_events_subsc_req_data_t *subsc_new(int num_events, const OpenAPI_npcf_af_event_e *events)
{
    OpenAPI_events_subsc_req_data_t *subsc = ogs_calloc(1, sizeof(*subsc));
    int i;

    ogs_assert(subsc);
    subsc->events = OpenAPI_list_create();
    for (i = 0; i < num_events; i++) {
        OpenAPI_af_event_subscription_t *event = ogs_calloc(1, sizeof(*event));

        ogs_assert(event);
        event->event = events[i];
        event->notif_method = OpenAPI_af_notif_method_EVENT_DETECTION;
        OpenAPI_list_add(subsc->events, event);
    }
    return subsc;
}

static void subsc_free(OpenAPI_events_subsc_req_data_t *subsc)
{
    OpenAPI_lnode_t *node = NULL;

    OpenAPI_list_for_each(subsc->events, node)
        ogs_free(node->data);
    OpenAPI_list_free(subsc->events);
    ogs_free(subsc);
}

/* The number of events that the PUT request of the subscription carries, or -1 if it carries none */
static int put_events(abts_case *tc, pcf_app_session_t *sess)
{
    ogs_sbi_request_t *request = pcf_policyauthorization_req_subscribe_event(sess);
    cJSON *json = content_of(tc, request), *events;
    int count = -1;

    events = cJSON_GetObjectItemCaseSensitive(json, "events");
    if (cJSON_IsArray(events)) count = cJSON_GetArraySize(events);
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    return count;
}

/*
 * TS 29.514 V19.8.0 clause 4.2.6.2: the PUT request of the events subscription carries the events to be subscribed, each of them once,
 * also when the application session was created without any event.
 */
static void subscribe_merge_func(abts_case *tc, void *data)
{
    static const OpenAPI_npcf_af_event_e created[] = {OpenAPI_npcf_af_event_QOS_NOTIF, OpenAPI_npcf_af_event_FAILED_RESOURCES_ALLOCATION};
    static const OpenAPI_npcf_af_event_e again[] = {OpenAPI_npcf_af_event_QOS_NOTIF};
    static const OpenAPI_npcf_af_event_e more[] = {OpenAPI_npcf_af_event_USAGE_REPORT};
    pcf_app_session_options_t options;
    pcf_app_session_t *sess;
    OpenAPI_events_subsc_req_data_t *subsc;
    ogs_sbi_request_t *request;
    int i;

    /* two events at creation: an event that is subscribed again is not entered twice, a new one is added */
    sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    memset(&options, 0, sizeof(options));
    options.events = PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF | PCF_APP_SESSION_EVENT_TYPE_FAILED_RESOURCES_ALLOCATION;
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) ogs_sbi_request_free(request);
    sess->pcf_app_session_id = ogs_strdup("42");
    subsc = subsc_new(1, again);
    ABTS_INT_EQUAL(tc, 0, merge_event_subsc_to_app_session_context(sess, subsc));
    subsc_free(subsc);
    ABTS_INT_EQUAL(tc, 2, put_events(tc, sess));
    subsc = subsc_new(1, more);
    ABTS_INT_EQUAL(tc, 1, merge_event_subsc_to_app_session_context(sess, subsc));
    subsc_free(subsc);
    ABTS_INT_EQUAL(tc, 3, put_events(tc, sess));
    _pcf_app_session_free(sess);

    /* no event at creation: the first subscription has an event to send */
    sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    memset(&options, 0, sizeof(options));
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) ogs_sbi_request_free(request);
    sess->pcf_app_session_id = ogs_strdup("42");
    for (i = 0; i < 2; i++) {
        subsc = subsc_new(1, more);
        ABTS_INT_EQUAL(tc, i == 0 ? 1 : 0, merge_event_subsc_to_app_session_context(sess, subsc));
        subsc_free(subsc);
    }
    ABTS_INT_EQUAL(tc, 1, put_events(tc, sess));
    _pcf_app_session_free(sess);
}

/* TS 29.514 V19.8.0 table 5.6.2.6-1: events has 1..N entries, so a request that subscribes to no event carries no evSubsc */
static void create_events_func(abts_case *tc, void *data)
{
    static const int masks[] = {PCF_APP_SESSION_EVENT_TYPE_NONE, PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF};
    int i;

    for (i = 0; i < 2; i++) {
        pcf_app_session_t *sess = app_session_new("10.45.0.2", masks[i]);
        pcf_app_session_options_t options;
        ogs_sbi_request_t *request;
        cJSON *json, *req_data, *ev_subsc;

        memset(&options, 0, sizeof(options));
        options.events = masks[i];
        request = pcf_policyauthorization_request_create(sess, NULL, &options);
        json = content_of(tc, request);
        req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
        ABTS_PTR_NOTNULL(tc, req_data);
        ev_subsc = cJSON_GetObjectItemCaseSensitive(req_data, "evSubsc");
        if (masks[i] == PCF_APP_SESSION_EVENT_TYPE_NONE) {
            ABTS_TRUE(tc, ev_subsc == NULL);
        } else {
            ABTS_PTR_NOTNULL(tc, ev_subsc);
            ABTS_INT_EQUAL(tc, 1, cJSON_GetArraySize(cJSON_GetObjectItemCaseSensitive(ev_subsc, "events")));
            ABTS_PTR_NOTNULL(tc, string_of(ev_subsc, "notifUri"));
        }
        if (json) cJSON_Delete(json);
        if (request) ogs_sbi_request_free(request);
        _pcf_app_session_free(sess);
    }
}

/*
 * TS 29.514 V19.8.0 table 5.8-1: QoSMonitoring (16) requires EnhancedSubscriptionToNotification (15), which includes the notification
 * correlation identifier of a subscription to an event (notifCorreId of table 5.6.2.6-1).
 */
static void create_features_func(abts_case *tc, void *data)
{
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    pcf_app_session_options_t options;
    static const OpenAPI_npcf_af_event_e event[] = {OpenAPI_npcf_af_event_QOS_MONITORING};
    OpenAPI_events_subsc_req_data_t *subsc = subsc_new(1, event);
    ogs_sbi_request_t *request;
    cJSON *json, *req_data, *ev_subsc;
    uint64_t lo = 0, hi = 0;

    subsc->notif_corre_id = (char *)"correlation-1";
    memset(&options, 0, sizeof(options));
    options.events_subscription = subsc;
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    json = content_of(tc, request);
    req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
    ABTS_PTR_NOTNULL(tc, req_data);
    if (req_data) {
        ABTS_PTR_NOTNULL(tc, string_of(req_data, "suppFeat"));
        /* TS 29.571 V19.8.0 clause 5.2.2: hexadecimal characters, feature n is the n-th bit from the right end of the string: 2, 15, 16, 17, 28, 44, 59, 61, 63, 68, 69 */
        ABTS_STR_EQUAL(tc, "18540008000801c002", string_of(req_data, "suppFeat") ? string_of(req_data, "suppFeat") : "");
        if (string_of(req_data, "suppFeat"))
            ogs_sbi_features_from_string(string_of(req_data, "suppFeat"), &lo, &hi);
        ABTS_TRUE(tc, lo & ((uint64_t)1 << (16 - 1)));
        ABTS_TRUE(tc, lo & ((uint64_t)1 << (15 - 1)));
        ev_subsc = cJSON_GetObjectItemCaseSensitive(req_data, "evSubsc");
        ABTS_PTR_NOTNULL(tc, ev_subsc);
        ABTS_STR_EQUAL(tc, "correlation-1", string_of(ev_subsc, "notifCorreId") ? string_of(ev_subsc, "notifCorreId") : "");
    }
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    subsc->notif_corre_id = NULL;
    subsc_free(subsc);
    _pcf_app_session_free(sess);
}

/*
 * TS 29.514 V19.8.0 table 5.6.2.3-1: resPrio is optional and the PCF may take it into account, so none is sent unless the application asks (CONSUMERS
 * audit O1); sponStatus is a matter of the SponsoredConnectivity feature and the absence of it means enabled, so it is sent only with the identities of
 * a sponsor (O7).
 */
static void create_options_func(abts_case *tc, void *data)
{
    static const struct {
        const char *asp_id, *spon_id;
        bool enabled;
        OpenAPI_reserv_priority_e priority;
        const char *spon_status, *res_prio;
    } cases[] = {
        {NULL, NULL, false, OpenAPI_reserv_priority_NULL, NULL, NULL},
        {NULL, NULL, true, OpenAPI_reserv_priority_NULL, NULL, NULL},
        {"asp-1", "sponsor-1", true, OpenAPI_reserv_priority_PRIO_5, "SPONSOR_ENABLED", "PRIO_5"},
        {"asp-1", "sponsor-1", false, OpenAPI_reserv_priority_NULL, "SPONSOR_DISABLED", NULL},
        {"asp-1", NULL, true, OpenAPI_reserv_priority_PRIO_16, NULL, "PRIO_16"},
    };
    int i;

    for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
        pcf_app_session_options_t options;
        ogs_sbi_request_t *request;
        cJSON *json, *req_data;

        memset(&options, 0, sizeof(options));
        options.asp_id = cases[i].asp_id;
        options.spon_id = cases[i].spon_id;
        options.sponsoring_enabled = cases[i].enabled;
        options.res_prio = cases[i].priority;
        request = pcf_policyauthorization_request_create(sess, NULL, &options);
        json = content_of(tc, request);
        req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
        ABTS_PTR_NOTNULL(tc, req_data);
        if (req_data) {
            ABTS_STR_EQUAL(tc, cases[i].spon_status ? cases[i].spon_status : "(none)", string_of(req_data, "sponStatus") ? string_of(req_data, "sponStatus") : "(none)");
            ABTS_STR_EQUAL(tc, cases[i].res_prio ? cases[i].res_prio : "(none)", string_of(req_data, "resPrio") ? string_of(req_data, "resPrio") : "(none)");
        }
        if (json) cJSON_Delete(json);
        if (request) ogs_sbi_request_free(request);
        _pcf_app_session_free(sess);
    }
    /* an update does not speak of the priority either */
    {
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
        OpenAPI_list_t *media_component_rm = media_component_rm_new();
        ogs_sbi_request_t *request;
        cJSON *json, *req_data;

        sess->pcf_app_session_id = ogs_strdup("42");
        request = pcf_policyauthorization_request_update(sess, media_component_rm);
        json = content_of(tc, request);
        req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
        ABTS_PTR_NOTNULL(tc, req_data);
        if (req_data) ABTS_TRUE(tc, cJSON_GetObjectItemCaseSensitive(req_data, "resPrio") == NULL);
        if (json) cJSON_Delete(json);
        if (request) ogs_sbi_request_free(request);
        pcf_media_components_rm_free(media_component_rm);
        _pcf_app_session_free(sess);
    }
}

/*
 * 39db383ffc68 (issue 469), 19123154149a (issue 198) and c0fbeab58faa (issue 38): the AF application identifier of the AppSessionContextReqData
 * (afAppId, TS 29.514 table 5.6.2.3-1) is the one that the application gives, and is left out when it gives none.
 */
static void af_app_id_39db383ffc68_func(abts_case *tc, void *data)
{
    static const char *const cases[] = { NULL, "com.example.app", "0123456789abcdef" };
    int i;

    for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
        pcf_app_session_options_t options;
        ogs_sbi_request_t *request;
        cJSON *json, *req_data;

        memset(&options, 0, sizeof(options));
        options.af_app_id = cases[i];
        request = pcf_policyauthorization_request_create(sess, NULL, &options);
        json = content_of(tc, request);
        req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
        ABTS_PTR_NOTNULL(tc, req_data);
        if (req_data) ABTS_STR_EQUAL(tc, cases[i] ? cases[i] : "(none)", string_of(req_data, "afAppId") ? string_of(req_data, "afAppId") : "(none)");
        if (json) cJSON_Delete(json);
        if (request) ogs_sbi_request_free(request);
        _pcf_app_session_free(sess);
    }
}

/*
 * TS 29.501 V19.5.0 clause 4.4.1 and RFC 3986 clause 3.2.2: the authority of a URI holds an IPv6 address in square brackets; the URIs of a PCF with an
 * IPv6 address are those of the operations of clause 4.2.
 */
static void ipv6_pcf_func(abts_case *tc, void *data)
{
    ogs_sockaddr_t *address = NULL;
    pcf_session_t *session6;
    pcf_app_session_t *sess;
    pcf_app_session_options_t options;
    ogs_sbi_request_t *request;
    OpenAPI_list_t *media_component_rm = media_component_rm_new();
    char *authority;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "::1", 7777, 0));
    authority = _pcf_authority(address);
    ABTS_STR_EQUAL(tc, "[::1]:7777", authority);
    ogs_free(authority);
    session6 = pcf_session_new(address);
    ogs_freeaddrinfo(address);
    ABTS_PTR_NOTNULL(tc, session6);
    if (!session6) { pcf_media_components_rm_free(media_component_rm); return; }

    sess = app_session_new_on(session6, "10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);
    memset(&options, 0, sizeof(options));
    options.events = PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF;
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) {
        ABTS_STR_EQUAL(tc, "http://[::1]:7777/npcf-policyauthorization/v1/app-sessions", request->h.uri ? request->h.uri : "");
        ogs_sbi_request_free(request);
    }
    sess->pcf_app_session_id = ogs_strdup("42");
    request = pcf_policyauthorization_request_update(sess, media_component_rm);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) {
        ABTS_STR_EQUAL(tc, "http://[::1]:7777/npcf-policyauthorization/v1/app-sessions/42", request->h.uri ? request->h.uri : "");
        ogs_sbi_request_free(request);
    }
    request = pcf_policyauthorization_request_delete(sess);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) {
        ABTS_STR_EQUAL(tc, "http://[::1]:7777/npcf-policyauthorization/v1/app-sessions/42/delete", request->h.uri ? request->h.uri : "");
        ogs_sbi_request_free(request);
    }
    request = pcf_policyauthorization_req_unsubscribe_event(sess);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) {
        ABTS_STR_EQUAL(tc, "http://[::1]:7777/npcf-policyauthorization/v1/app-sessions/42/events-subscription", request->h.uri ? request->h.uri : "");
        ogs_sbi_request_free(request);
    }
    pcf_media_components_rm_free(media_component_rm);
    pcf_session_free(session6);
}

/*
 * TS 29.501 V19.5.0 clause 4.6.1.1.1.2 and TS 29.514 V19.8.0 clause 4.2.2.2: the Location of the 201 is the URI of the created context, absolute
 * or relative to the target URI of the POST, and the URIs of the later operations are built from it (CONSUMERS audit O4).
 */
static void location_func(abts_case *tc, void *data)
{
    static const struct { const char *location, *path; } cases[] = {
        {"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42", "/npcf-policyauthorization/v1/app-sessions/42"},
        {"http://[::1]:7777/prefix/npcf-policyauthorization/v1/app-sessions/42/", "/prefix/npcf-policyauthorization/v1/app-sessions/42"},
        {"/npcf-policyauthorization/v1/app-sessions/42?x=1#f", "/npcf-policyauthorization/v1/app-sessions/42"},
        {"//pcf.example/a/b/../c", "/a/c"},
        {"app-sessions/42", "/npcf-policyauthorization/v1/app-sessions/42"},
        {"../v1/app-sessions/42", "/npcf-policyauthorization/v1/app-sessions/42"},
        {"http://pcf.example", NULL},
        {"", NULL},
    };
    static const char *locations[] = {
        "http://127.0.0.13:7777/prefix/npcf-policyauthorization/v1/app-sessions/42",
        "/prefix/npcf-policyauthorization/v1/app-sessions/42",
        "app-sessions/42"
    };
    static const char *expected_uri[] = {
        "http://127.0.0.13:7777/prefix/npcf-policyauthorization/v1/app-sessions/42",
        "http://127.0.0.13:7777/prefix/npcf-policyauthorization/v1/app-sessions/42",
        "http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42"
    };
    int i;

    for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        char *path = _location_path(cases[i].location, "/npcf-policyauthorization/v1/app-sessions");

        ABTS_STR_EQUAL(tc, cases[i].path ? cases[i].path : "(none)", path ? path : "(none)");
        if (path) ogs_free(path);
    }
    for (i = 0; i < 3; i++) {
        outcome_t outcome;
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);
        OpenAPI_list_t *media_component_rm = media_component_rm_new();
        ogs_sbi_request_t *request;

        memset(&outcome, 0, sizeof(outcome));
        sess->result.callback = result_callback;
        sess->result.user_data = &outcome;
        sess->operation = PCF_APP_SESSION_OP_CREATE;
        answer(tc, sess, "POST", "app-sessions", 201, locations[i], "{\"ascRespData\":{\"suppFeat\":\"2\"}}");
        ABTS_TRUE(tc, outcome.success);
        ABTS_STR_EQUAL(tc, "42", sess->pcf_app_session_id ? sess->pcf_app_session_id : "(none)");
        /* the URIs of the operations that follow are those of the context that the PCF named */
        request = pcf_policyauthorization_request_update(sess, media_component_rm);
        ABTS_PTR_NOTNULL(tc, request);
        if (request) {
            ABTS_STR_EQUAL(tc, expected_uri[i], request->h.uri ? request->h.uri : "");
            ogs_sbi_request_free(request);
        }
        pcf_media_components_rm_free(media_component_rm);
        _pcf_app_session_free(sess);
    }
}

/*
 * TS 29.501 V19.5.0 clause 4.6.1.1.1.2: the body of the 201 "should" hold the created resource, and TS 29.514 V19.8.0 table 5.6.2.3-1 has the features
 * "only when feature negotiation needs to take place" while clause 5.8 has the PCF indicate them: the context that the PCF created is kept, with no
 * optional feature (CR-055, CONSUMERS audit O8).
 */
static void create_no_features_func(abts_case *tc, void *data)
{
    static const char *answers[] = {NULL, "{\"ascRespData\":{}}"};
    int i;

    for (i = 0; i < 2; i++) {
        outcome_t outcome;
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);

        memset(&outcome, 0, sizeof(outcome));
        sess->result.callback = result_callback;
        sess->result.user_data = &outcome;
        sess->operation = PCF_APP_SESSION_OP_CREATE;
        sess->policyauthorization_features = PCF_LIB_FEATURES;
        answer(tc, sess, "POST", "app-sessions", 201, CREATED_URI, answers[i]);
        ABTS_INT_EQUAL(tc, 1, outcome.calls);
        ABTS_TRUE(tc, outcome.success);
        ABTS_TRUE(tc, outcome.features == 0);
        if (outcome.success) {
            ABTS_STR_EQUAL(tc, "42", sess->pcf_app_session_id ? sess->pcf_app_session_id : "(none)");
            _pcf_app_session_free(sess);
        }
    }
}

/*
 * TS 29.514 V19.8.0 clause 4.2.2.2 and table 5.3.2.3.1-3: an error answer has the cause of its ProblemDetails and may have a Retry-After; the 303 See
 * Other has the Location of the existing context (CONSUMERS audit O2, O3).
 */
static void answer_result_func(abts_case *tc, void *data)
{
    outcome_t outcome;
    pcf_app_session_t *sess;

    sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);
    memset(&outcome, 0, sizeof(outcome));
    sess->result.callback = result_callback;
    sess->result.user_data = &outcome;
    sess->operation = PCF_APP_SESSION_OP_CREATE;
    answer_with(tc, sess, "POST", "app-sessions", 403, NULL,
                "{\"title\":\"Forbidden\",\"status\":403,\"cause\":\"REQUESTED_SERVICE_NOT_AUTHORIZED\"}", "120");
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_INT_EQUAL(tc, PCF_APP_SESSION_OP_CREATE, outcome.operation);
    ABTS_TRUE(tc, !outcome.success);
    ABTS_INT_EQUAL(tc, 403, outcome.http_status);
    ABTS_STR_EQUAL(tc, "REQUESTED_SERVICE_NOT_AUTHORIZED", outcome.problem_cause);
    ABTS_INT_EQUAL(tc, 120, outcome.retry_after);
    ABTS_STR_EQUAL(tc, "", outcome.redirect_location);

    sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);
    memset(&outcome, 0, sizeof(outcome));
    sess->result.callback = result_callback;
    sess->result.user_data = &outcome;
    sess->operation = PCF_APP_SESSION_OP_CREATE;
    answer(tc, sess, "POST", "app-sessions", 303, "http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/41", NULL);
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_TRUE(tc, !outcome.success);
    ABTS_INT_EQUAL(tc, 303, outcome.http_status);
    ABTS_STR_EQUAL(tc, "http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/41", outcome.redirect_location);
    ABTS_INT_EQUAL(tc, -1, outcome.retry_after);

    /* a refused update, with a date as the retry interval far in the future */
    sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    memset(&outcome, 0, sizeof(outcome));
    sess->pcf_app_session_id = ogs_strdup("42");
    sess->result.callback = result_callback;
    sess->result.user_data = &outcome;
    sess->operation = PCF_APP_SESSION_OP_UPDATE;
    answer_with(tc, sess, "PATCH", "app-sessions/42", 403, NULL, "{\"title\":\"Forbidden\",\"status\":403,\"cause\":\"X\"}",
                "Fri, 31 Dec 2100 23:59:59 GMT");
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_TRUE(tc, !outcome.success);
    ABTS_INT_EQUAL(tc, PCF_APP_SESSION_OP_UPDATE, outcome.operation);
    ABTS_TRUE(tc, outcome.retry_after > 1000000);
    _pcf_app_session_free(sess);
}

/* RFC 9110 clause 10.2.3: Retry-After is a number of seconds or a date */
static void retry_after_func(abts_case *tc, void *data)
{
    ABTS_INT_EQUAL(tc, 120, _retry_after_seconds("120", 946684800));
    ABTS_INT_EQUAL(tc, 7, _retry_after_seconds(" 7 ", 946684800));
    ABTS_INT_EQUAL(tc, 0, _retry_after_seconds("0", 946684800));
    ABTS_INT_EQUAL(tc, 60, _retry_after_seconds("Sat, 01 Jan 2000 00:01:00 GMT", 946684800));
    ABTS_INT_EQUAL(tc, 0, _retry_after_seconds("Sat, 01 Jan 2000 00:01:00 GMT", 946684800 + 3600));
    ABTS_INT_EQUAL(tc, -1, _retry_after_seconds("soon", 946684800));
    ABTS_INT_EQUAL(tc, -1, _retry_after_seconds("12x", 946684800));
    ABTS_INT_EQUAL(tc, -1, _retry_after_seconds("", 946684800));
    ABTS_INT_EQUAL(tc, -1, _retry_after_seconds(NULL, 946684800));
    ABTS_INT_EQUAL(tc, 2147483647, _retry_after_seconds("99999999999", 946684800));
}

#define EVENT_BIT(event) (1 << (event))

/*
 * TS 29.514 V19.8.0 clauses 4.2.2.2, 4.2.3.2, 4.2.4.3 and 4.2.6.2: the EventsNotification that the PCF puts into its answer (evsNotif of the
 * AppSessionContext, evNotifs of the EventsSubscPutData) is what a notification would carry, and reaches the callbacks of those events (O5).
 */
static void answer_notifications_func(abts_case *tc, void *data)
{
    outcome_t outcome;
    pcf_app_session_t *sess;

    /* create */
    sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    memset(&outcome, 0, sizeof(outcome));
    outcome.retry_after = -1;
    _pcf_app_session_add_event_notification(sess, PCF_APP_SESSION_EVENT_TYPE_SUCCESSFUL_RESOURCES_ALLOCATION, counting_callback, &outcome);
    sess->operation = PCF_APP_SESSION_OP_CREATE;
    answer(tc, sess, "POST", "app-sessions", 201, CREATED_URI,
           "{\"ascRespData\":{\"suppFeat\":\"2\"},\"evsNotif\":{\"evSubsUri\":\"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42/events-subscription\",\"evNotifs\":[{\"event\":\"SUCCESSFUL_RESOURCES_ALLOCATION\"}]}}");
    ABTS_INT_EQUAL(tc, EVENT_BIT(OpenAPI_npcf_af_event_SUCCESSFUL_RESOURCES_ALLOCATION), outcome.notifications);

    /* update */
    memset(&outcome, 0, sizeof(outcome));
    _pcf_app_session_add_event_notification(sess, PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF, counting_callback, &outcome);
    sess->operation = PCF_APP_SESSION_OP_UPDATE;
    answer(tc, sess, "PATCH", "app-sessions/42", 200,  NULL,
           "{\"ascReqData\":{\"notifUri\":\"http://127.0.0.1:9999/n\",\"suppFeat\":\"2\"},\"evsNotif\":{\"evSubsUri\":\"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42/events-subscription\",\"evNotifs\":[{\"event\":\"QOS_NOTIF\"}]}}");
    ABTS_INT_EQUAL(tc, EVENT_BIT(OpenAPI_npcf_af_event_QOS_NOTIF), outcome.notifications);

    /* subscription: the EventsSubscPutData "may contain the notification of the already met events" */
    memset(&outcome, 0, sizeof(outcome));
    sess->operation = PCF_APP_SESSION_OP_EVENTS;
    answer(tc, sess, "PUT", "app-sessions/42/events-subscription", 200, NULL,
           "{\"events\":[{\"event\":\"QOS_NOTIF\",\"notifMethod\":\"EVENT_DETECTION\"}],\"evSubsUri\":\"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42/events-subscription\",\"evNotifs\":[{\"event\":\"QOS_NOTIF\"}]}");
    ABTS_INT_EQUAL(tc, EVENT_BIT(OpenAPI_npcf_af_event_QOS_NOTIF), outcome.notifications);

    /* delete: the usage report of clause 4.2.4.3 */
    memset(&outcome, 0, sizeof(outcome));
    _pcf_app_session_add_event_notification(sess, PCF_APP_SESSION_EVENT_TYPE_USAGE_REPORT, counting_callback, &outcome);
    sess->operation = PCF_APP_SESSION_OP_DELETE;
    answer(tc, sess, "POST", "app-sessions/42/delete", 200, NULL,
           "{\"ascReqData\":{\"notifUri\":\"http://127.0.0.1:9999/n\",\"suppFeat\":\"2\"},\"evsNotif\":{\"evSubsUri\":\"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42/events-subscription\",\"evNotifs\":[{\"event\":\"USAGE_REPORT\"}]}}");
    ABTS_INT_EQUAL(tc, EVENT_BIT(OpenAPI_npcf_af_event_USAGE_REPORT), outcome.notifications);
    /* the answer ended the object: it is not freed again */
}

/*
 * TS 29.514 V19.8.0 clause 4.2.7.2: the DELETE of the Events Subscription removes all its events, and the library forgets them with the callbacks
 * registered for them: a later subscription sends only the events that it names (CONSUMERS audit O10).
 */
static void unsubscribe_func(abts_case *tc, void *data)
{
    static const OpenAPI_npcf_af_event_e more[] = {OpenAPI_npcf_af_event_USAGE_REPORT};
    outcome_t outcome;
    pcf_app_session_options_t options;
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF | PCF_APP_SESSION_EVENT_TYPE_FAILED_RESOURCES_ALLOCATION);
    OpenAPI_events_subsc_req_data_t *subsc;
    ogs_sbi_request_t *request;

    memset(&options, 0, sizeof(options));
    options.events = PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF | PCF_APP_SESSION_EVENT_TYPE_FAILED_RESOURCES_ALLOCATION;
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) ogs_sbi_request_free(request);
    sess->pcf_app_session_id = ogs_strdup("42");
    ABTS_INT_EQUAL(tc, 2, put_events(tc, sess));
    ABTS_INT_EQUAL(tc, 1, (int)ogs_list_count(&sess->pcf_event_notifications));

    memset(&outcome, 0, sizeof(outcome));
    sess->result.callback = result_callback;
    sess->result.user_data = &outcome;
    sess->operation = PCF_APP_SESSION_OP_EVENTS;
    answer(tc, sess, "DELETE", "app-sessions/42/events-subscription", 204, NULL, NULL);
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_INT_EQUAL(tc, PCF_APP_SESSION_OP_EVENTS, outcome.operation);
    ABTS_TRUE(tc, outcome.success);
    ABTS_INT_EQUAL(tc, 0, (int)ogs_list_count(&sess->pcf_event_notifications));

    subsc = subsc_new(1, more);
    ABTS_INT_EQUAL(tc, 1, merge_event_subsc_to_app_session_context(sess, subsc));
    subsc_free(subsc);
    ABTS_INT_EQUAL(tc, 1, put_events(tc, sess));
    _pcf_app_session_free(sess);

    /* an answer that is not 204 leaves the subscription as it was */
    sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);
    memset(&options, 0, sizeof(options));
    options.events = PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF;
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    if (request) ogs_sbi_request_free(request);
    sess->pcf_app_session_id = ogs_strdup("42");
    memset(&outcome, 0, sizeof(outcome));
    sess->result.callback = result_callback;
    sess->result.user_data = &outcome;
    sess->operation = PCF_APP_SESSION_OP_EVENTS;
    answer(tc, sess, "DELETE", "app-sessions/42/events-subscription", 404, NULL, "{\"title\":\"Not Found\",\"status\":404}");
    ABTS_TRUE(tc, !outcome.success);
    ABTS_INT_EQUAL(tc, 1, (int)ogs_list_count(&sess->pcf_event_notifications));
    ABTS_INT_EQUAL(tc, 1, put_events(tc, sess));
    _pcf_app_session_free(sess);
}

/*
 * TS 29.514 V19.8.0 table 5.6.2.6-1 and clause 4.2.6.2: the details of an events subscription (the QoS monitoring parameters and thresholds, the
 * notification correlation identifier) given to a later subscription are sent with it (CONSUMERS audit O12).
 */
static void subscribe_details_func(abts_case *tc, void *data)
{
    static const OpenAPI_npcf_af_event_e monitoring[] = {OpenAPI_npcf_af_event_QOS_MONITORING};
    pcf_app_session_options_t options;
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    OpenAPI_events_subsc_req_data_t *subsc = subsc_new(1, monitoring);
    ogs_sbi_request_t *request;
    cJSON *json, *params, *qos_mon;

    memset(&options, 0, sizeof(options));
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    if (request) ogs_sbi_request_free(request);
    sess->pcf_app_session_id = ogs_strdup("42");

    subsc->req_qos_mon_params = OpenAPI_list_create();
    OpenAPI_list_add(subsc->req_qos_mon_params, (void *)(intptr_t)OpenAPI_requested_qos_monitoring_parameter_DOWNLINK);
    subsc->qos_mon = ogs_calloc(1, sizeof(*subsc->qos_mon));
    subsc->qos_mon->is_rep_thresh_dl = true;
    subsc->qos_mon->rep_thresh_dl = 10;
    subsc->notif_corre_id = ogs_strdup("correlation-2");
    ABTS_INT_EQUAL(tc, 1, merge_event_subsc_to_app_session_context(sess, subsc) > 0);
    OpenAPI_list_free(subsc->req_qos_mon_params);
    subsc->req_qos_mon_params = NULL;
    ogs_free(subsc->qos_mon);
    subsc->qos_mon = NULL;
    ogs_free(subsc->notif_corre_id);
    subsc->notif_corre_id = NULL;
    subsc_free(subsc);

    request = pcf_policyauthorization_req_subscribe_event(sess);
    json = content_of(tc, request);
    params = cJSON_GetObjectItemCaseSensitive(json, "reqQosMonParams");
    ABTS_TRUE(tc, cJSON_IsArray(params) && cJSON_GetArraySize(params) == 1);
    if (cJSON_IsArray(params) && cJSON_GetArraySize(params) == 1)
        ABTS_STR_EQUAL(tc, "DOWNLINK", cJSON_GetArrayItem(params, 0)->valuestring);
    qos_mon = cJSON_GetObjectItemCaseSensitive(json, "qosMon");
    ABTS_PTR_NOTNULL(tc, qos_mon);
    if (qos_mon) {
        cJSON *threshold = cJSON_GetObjectItemCaseSensitive(qos_mon, "repThreshDl");
        ABTS_TRUE(tc, cJSON_IsNumber(threshold) && threshold->valueint == 10);
    }
    ABTS_STR_EQUAL(tc, "correlation-2", string_of(json, "notifCorreId") ? string_of(json, "notifCorreId") : "");
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    _pcf_app_session_free(sess);
}

/*
 * The answer to the deletion of one application session context ends that object and no other: another one of the same PCF session that the PCF has
 * not answered yet has no identifier to compare.
 */
static void delete_sibling_func(abts_case *tc, void *data)
{
    outcome_t outcome;
    pcf_app_session_t *pending = app_session_new("10.45.0.3", PCF_APP_SESSION_EVENT_TYPE_NONE);
    pcf_app_session_t *deleted = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);

    memset(&outcome, 0, sizeof(outcome));
    deleted->pcf_app_session_id = ogs_strdup("42");
    deleted->result.callback = result_callback;
    deleted->result.user_data = &outcome;
    deleted->operation = PCF_APP_SESSION_OP_DELETE;
    answer(tc, deleted, "POST", "app-sessions/42/delete", 204, NULL, NULL);
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_TRUE(tc, outcome.success);
    ABTS_TRUE(tc, _pcf_app_session_exists(pending));
    ABTS_TRUE(tc, !_pcf_app_session_exists(deleted));
    _pcf_app_session_free(pending);
}

/* TS 29.514 V19.8.0 clause 5.5.3 and 4.2.5.3: the termCause of the TerminationInfo of a termination request is given to the application (O14) */
static void termination_cause_func(abts_case *tc, void *data)
{
    static const char *bodies[] = {
        "{\"resUri\":\"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42\",\"termCause\":\"PDU_SESSION_TERMINATION\"}",
        "{\"resUri\":\"x\",\"termCause\":\"ALL_SDF_DEACTIVATION\"}",
        "not json",
        NULL
    };
    static const char *causes[] = {"PDU_SESSION_TERMINATION", "ALL_SDF_DEACTIVATION", "", ""};
    int i;

    for (i = 0; i < 4; i++) {
        outcome_t outcome;
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);

        memset(&outcome, 0, sizeof(outcome));
        sess->result.callback = result_callback;
        sess->result.user_data = &outcome;
        sess->operation = PCF_APP_SESSION_OP_TERMINATED;
        _pcf_app_session_set_answer(sess, 0, NULL);
        _pcf_app_session_set_termination_cause(sess, bodies[i]);
        ABTS_TRUE(tc, _pcf_app_session_change_callback_call(sess, true));
        ABTS_INT_EQUAL(tc, PCF_APP_SESSION_OP_TERMINATED, outcome.operation);
        ABTS_STR_EQUAL(tc, causes[i], outcome.termination_cause);
        _pcf_app_session_free(sess);
    }
}

/*
 * TS 29.500 V19.7.1 clause 6.6.2: "attributes or enumerated values" that relate to a feature "shall only be sent" if the feature is supported. The
 * AfEvent values and the attributes of the events subscription carry their feature in the column Applicability of TS 29.514 V19.8.0 tables 5.6.3.7-1,
 * 5.6.2.6-1 and 5.6.2.10-1; the library offers the features 2, 15, 16, 17, 28, 44, 59, 63, 68 and 69 (CONSUMERS audit O11, O13).
 */
static void features_gate_func(abts_case *tc, void *data)
{
    static const OpenAPI_npcf_af_event_e unmapped[] = {
        OpenAPI_npcf_af_event_EXTRA_UE_ADDR, OpenAPI_npcf_af_event_QOS_MON_CAP_REPO, OpenAPI_npcf_af_event_UE_REACH_STATUS_CH,
        OpenAPI_npcf_af_event_BAT_OFFSET_INFO, OpenAPI_npcf_af_event_URSP_ENF_INFO, OpenAPI_npcf_af_event_PACK_DEL_VAR,
        OpenAPI_npcf_af_event_RT_DELAY_TWO_QOS_FLOWS, OpenAPI_npcf_af_event_RATE_LIMIT_INFO_REPO, OpenAPI_npcf_af_event_UP_PATH_CHANGE,
        OpenAPI_npcf_af_event_CN_HEALTH_MONITOR, OpenAPI_npcf_af_event_UE_TEMPORARILY_UNAVAILABLE
    };
    static const OpenAPI_npcf_af_event_e offered[] = {
        OpenAPI_npcf_af_event_ACCESS_TYPE_CHANGE, OpenAPI_npcf_af_event_QOS_NOTIF, OpenAPI_npcf_af_event_QOS_MONITORING,
        OpenAPI_npcf_af_event_USAGE_REPORT, OpenAPI_npcf_af_event_L4S_SUPP, OpenAPI_npcf_af_event_SUCCESSFUL_RESOURCES_ALLOCATION
    };
    char what[96];
    int i;
    OpenAPI_events_subsc_req_data_t *subsc;
    ogs_sockaddr_t *ue_address = NULL;
    ue_network_identifier_t ue;
    pcf_app_session_options_t options;
    int sessions_before = (int)ogs_list_count(&session->pcf_app_sessions);

    /* the 11 events that have no callback bit (or whose feature the library does not offer) are not sent */
    for (i = 0; i < (int)(sizeof(unmapped) / sizeof(unmapped[0])); i++) {
        subsc = subsc_new(1, &unmapped[i]);
        ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
        subsc_free(subsc);
    }
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_ANI_REPORT, NULL, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, strstr(what, "ANI_REPORT") != NULL);
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_OUT_OF_CREDIT, NULL, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    /* the events of the features that are offered, and those of no feature, are */
    for (i = 0; i < (int)(sizeof(offered) / sizeof(offered[0])); i++) {
        subsc = subsc_new(1, &offered[i]);
        ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
        subsc_free(subsc);
    }
    ABTS_TRUE(tc, pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF | PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING |
                PCF_APP_SESSION_EVENT_TYPE_USAGE_REPORT, NULL, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    /* after the answer of the PCF only the features that both support: QOS_MONITORING needs feature 16 */
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING, NULL, PCF_LIB_FEATURES & ~((uint64_t)1 << 15), PCF_LIB_FEATURES_HI,
                what, sizeof(what)));
    ABTS_TRUE(tc, pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF, NULL, 0, 0, what, sizeof(what)));

    /* the attributes of the subscription */
    subsc = subsc_new(1, &offered[2]);
    subsc->notif_corre_id = (char *)"c";
    subsc->usg_thres = (OpenAPI_usage_threshold_t *)subsc;   /* only its presence is looked at */
    ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES & ~((uint64_t)1 << 1), PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, strstr(what, "usgThres") != NULL);
    subsc->usg_thres = NULL;
    subsc->notif_corre_id = NULL;
    subsc->is_avrg_wndw = true;                 /* EnQoSMon: offered, so only without it is it refused (qosmon_gate_func has the rest of feature 61) */
    ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES & ~((uint64_t)1 << 60), PCF_LIB_FEATURES_HI, what, sizeof(what)));
    subsc->is_avrg_wndw = false;
    subsc->is_direct_notif_ind = true;          /* ExposureToEAS or EnQoSMon: refused because the library does not receive the direct notification */
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    subsc->is_direct_notif_ind = false;
    ((OpenAPI_af_event_subscription_t *)subsc->events->first->data)->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_CONGESTION;
    ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES & ~((uint64_t)1 << 60), PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ((OpenAPI_af_event_subscription_t *)subsc->events->first->data)->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_NULL;
    ((OpenAPI_af_event_subscription_t *)subsc->events->first->data)->notif_method = OpenAPI_af_notif_method_PERIODIC;
    ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES & ~((uint64_t)1 << 14), PCF_LIB_FEATURES_HI, what, sizeof(what)));
    subsc_free(subsc);

    /* the creation of an application session context with such an event is refused, and nothing is sent */
    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue_address, AF_UNSPEC, "10.45.0.2", 0, 0));
    memset(&ue, 0, sizeof(ue));
    ue.address = ue_address;
    memset(&options, 0, sizeof(options));
    options.events = PCF_APP_SESSION_EVENT_TYPE_ANI_REPORT;
    ABTS_TRUE(tc, !pcf_session_create_app_session_with_options(session, &ue, &options, NULL, notification_callback, NULL, result_callback, NULL));
    ABTS_INT_EQUAL(tc, sessions_before, (int)ogs_list_count(&session->pcf_app_sessions));
    ogs_freeaddrinfo(ue_address);

    /* and so is the subscription to it later */
    {
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);

        sess->pcf_app_session_id = ogs_strdup("42");
        sess->policyauthorization_features = PCF_LIB_FEATURES & ~((uint64_t)1 << 15);     /* QoSMonitoring was not negotiated */
        subsc = subsc_new(1, &offered[2]);
        ABTS_TRUE(tc, !pcf_app_session_subscribe_event(sess, subsc, notification_callback, NULL));
        ABTS_INT_EQUAL(tc, 1, (int)ogs_list_count(&sess->pcf_event_notifications));
        subsc_free(subsc);
        _pcf_app_session_free(sess);
    }
}

/*
 * TS 29.514 V19.8.0 clauses 4.2.2.32 and 4.2.2.43: a consumer that provides alternative service requirements "shall also subscribe" to the outcome of the
 * resources allocation and to the QoS notification control, and one that gives the indication of ECN marking for L4S shall subscribe to L4S_SUPP.
 */
static OpenAPI_list_t *media_component_new(bool alternatives, OpenAPI_uplink_downlink_support_e l4s)
{
    OpenAPI_list_t *list = OpenAPI_list_create();
    OpenAPI_media_component_t *component = ogs_calloc(1, sizeof(*component));

    ogs_assert(list && component);
    component->med_comp_n = 1;
    component->f_status = OpenAPI_flow_status_ENABLED;
    if (alternatives) {
        component->alt_ser_reqs = OpenAPI_list_create();
        OpenAPI_list_add(component->alt_ser_reqs, ogs_strdup("reference-1"));
    }
    component->l4s_ind = l4s;
    OpenAPI_list_add(list, OpenAPI_map_create(ogs_msprintf("%d", component->med_comp_n), component));
    return list;
}

static int event_count(cJSON *json, const char *event_name)
{
    cJSON *req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
    cJSON *ev_subsc = req_data ? cJSON_GetObjectItemCaseSensitive(req_data, "evSubsc") : NULL;
    cJSON *events = ev_subsc ? cJSON_GetObjectItemCaseSensitive(ev_subsc, "events") : NULL;
    cJSON *event;
    int count = 0;

    cJSON_ArrayForEach(event, events)
        if (string_of(event, "event") && !strcmp(string_of(event, "event"), event_name)) count++;
    return count;
}

static void companion_events_func(abts_case *tc, void *data)
{
    static const struct {
        bool alternatives;
        OpenAPI_uplink_downlink_support_e l4s;
        int events;
        int resources, qos_notif, l4s_supp;
    } cases[] = {
        {false, OpenAPI_uplink_downlink_support_NULL, PCF_APP_SESSION_EVENT_TYPE_NONE, 0, 0, 0},
        {true, OpenAPI_uplink_downlink_support_NULL, PCF_APP_SESSION_EVENT_TYPE_NONE, 1, 1, 0},
        /* given by the application: not listed twice */
        {true, OpenAPI_uplink_downlink_support_NULL, PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF | PCF_APP_SESSION_EVENT_TYPE_SUCCESSFUL_RESOURCES_ALLOCATION, 1, 1, 0},
        {false, OpenAPI_uplink_downlink_support_UL_DL, PCF_APP_SESSION_EVENT_TYPE_NONE, 0, 0, 1},
        {false, OpenAPI_uplink_downlink_support_DL, PCF_APP_SESSION_EVENT_TYPE_L4S_SUPP, 0, 0, 1},
    };
    int i;

    for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        pcf_app_session_t *sess = app_session_new("10.45.0.2", cases[i].events);
        pcf_app_session_options_t options;
        OpenAPI_list_t *components = media_component_new(cases[i].alternatives, cases[i].l4s);
        ogs_sbi_request_t *request;
        cJSON *json;

        memset(&options, 0, sizeof(options));
        options.events = cases[i].events;
        request = pcf_policyauthorization_request_create(sess, components, &options);
        json = content_of(tc, request);
        ABTS_INT_EQUAL(tc, cases[i].resources, event_count(json, "SUCCESSFUL_RESOURCES_ALLOCATION"));
        ABTS_INT_EQUAL(tc, cases[i].qos_notif, event_count(json, "QOS_NOTIF"));
        ABTS_INT_EQUAL(tc, cases[i].l4s_supp, event_count(json, "L4S_SUPP"));
        if (json) cJSON_Delete(json);
        if (request) ogs_sbi_request_free(request);
        pcf_media_components_free(components);
        _pcf_app_session_free(sess);
    }
}

/*
 * Implementation choice, text silent, see CONSUMERS audit O9: the update is a PATCH whether or not PatchCorrection (feature 28) was negotiated (TS 29.514
 * V19.8.0 clauses 4.2.3.2 and 5.8 give no other way to update a context).
 */
static void update_without_patch_correction_func(abts_case *tc, void *data)
{
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    OpenAPI_list_t *media_component_rm = media_component_rm_new();
    ogs_sbi_request_t *request;

    sess->pcf_app_session_id = ogs_strdup("42");
    sess->policyauthorization_features = 0;
    sess->policyauthorization_features_hi = 0;
    request = pcf_policyauthorization_request_update(sess, media_component_rm);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) {
        ABTS_STR_EQUAL(tc, OGS_SBI_HTTP_METHOD_PATCH, request->h.method);
        ogs_sbi_request_free(request);
    }
    pcf_media_components_rm_free(media_component_rm);
    _pcf_app_session_free(sess);
}

/*
 * Implementation choice, text silent, see CONSUMERS audit O6: the SUPI, GPSI and DNN that the application gives are kept and not sent; the UE address
 * binds the application session (TS 29.514 V19.8.0 table 5.6.2.3-1 notes 2 and 7: the PCF matches all it is given, with the DNN as given). The IP
 * domain is sent (TS 29.512 V19.7.0 clause 4.2.2.2 note 10).
 */
static void ue_identifier_func(abts_case *tc, void *data)
{
    ue_network_identifier_t ue;
    ogs_sockaddr_t *ue_address = NULL;
    pcf_app_session_t *sess;
    pcf_app_session_options_t options;
    ogs_sbi_request_t *request;
    cJSON *json, *req_data;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue_address, AF_UNSPEC, "10.45.0.2", 0, 0));
    memset(&ue, 0, sizeof(ue));
    ue.address = ue_address;
    ue.supi = (char *)"imsi-001010000000001";
    ue.gpsi = (char *)"msisdn-123456";
    ue.dnn = (char *)"internet";
    ue.ip_domain = (char *)"domain-1";
    sess = _pcf_app_session_new(session, &ue, PCF_APP_SESSION_EVENT_TYPE_NONE, notification_callback, NULL, NULL, NULL);
    ogs_freeaddrinfo(ue_address);
    ogs_assert(sess);
    sess->notif_url = ogs_strdup("http://127.0.0.1:9999/npcf-policyauthorization/v1/app-session-instance/1");
    memset(&options, 0, sizeof(options));
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    json = content_of(tc, request);
    req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
    ABTS_PTR_NOTNULL(tc, req_data);
    if (req_data) {
        ABTS_STR_EQUAL(tc, "10.45.0.2", string_of(req_data, "ueIpv4") ? string_of(req_data, "ueIpv4") : "");
        ABTS_TRUE(tc, cJSON_GetObjectItemCaseSensitive(req_data, "supi") == NULL);
        ABTS_TRUE(tc, cJSON_GetObjectItemCaseSensitive(req_data, "gpsi") == NULL);
        ABTS_TRUE(tc, cJSON_GetObjectItemCaseSensitive(req_data, "dnn") == NULL);
        /* the IP domain assists the session binding of an address that is not unique (TS 29.512 V19.7.0 clause 4.2.2.2 note 10) */
        ABTS_STR_EQUAL(tc, "domain-1", string_of(req_data, "ipDomain") ? string_of(req_data, "ipDomain") : "(none)");
    }
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    _pcf_app_session_free(sess);
}

typedef struct bdt_outcome_s {
    int calls;
    pcf_bdt_operation_t operation;
    bool success;
    int http_status;
} bdt_outcome_t;

static void bdt_callback(pcf_bdt_policy_t *policy, const pcf_bdt_result_t *result, void *user_data)
{
    bdt_outcome_t *outcome = user_data;

    outcome->calls++;
    outcome->operation = result->operation;
    outcome->success = result->success;
    outcome->http_status = result->http_status;
}

/* The answer of the PCF to a request about a BDT policy, as the client of the library hands it over */
static void bdt_answer(abts_case *tc, pcf_bdt_policy_t *policy, const char *method, int status, const char *location, const char *content)
{
    ogs_event_t *e = ogs_event_new(OGS_EVENT_SBI_CLIENT);
    ogs_sbi_response_t *response = ogs_sbi_response_new();

    ogs_assert(e && response);
    response->status = status;
    response->h.method = ogs_strdup(method);
    response->h.uri = ogs_strdup("http://127.0.0.13:7777/npcf-bdtpolicycontrol/v1/bdtpolicies/1");
    if (location) ogs_sbi_header_set(response->http.headers, OGS_SBI_LOCATION, location);
    if (content) {
        response->http.content = ogs_strdup(content);
        response->http.content_length = strlen(content);
        ogs_sbi_header_set(response->http.headers, OGS_SBI_CONTENT_TYPE, OGS_SBI_CONTENT_JSON_TYPE);
    }
    e->sbi.response = response;
    e->sbi.data = policy;
    e->sbi.state = OGS_OK;
    ABTS_TRUE(tc, pcf_session_process_event(e));
    ogs_event_free(e);
}

/*
 * TS 29.554 V19.2.1 clauses 4.2.3.2 and 5.3.3.3.2 (CONSUMERS audit O17): the selection of a transfer policy is answered with 204 and no body, or 200 with
 * the policy; both select it, and a refusal leaves the selection as it was.
 */
static void bdt_select_func(abts_case *tc, void *data)
{
    bdt_outcome_t outcome;
    pcf_bdt_policy_t *policy;

    memset(&outcome, 0, sizeof(outcome));
    policy = _pcf_bdt_policy_new(session, PCF_BDT_OP_CREATE, bdt_callback, &outcome);
    ABTS_PTR_NOTNULL(tc, policy);
    if (!policy) return;
    bdt_answer(tc, policy, "POST", 201, "http://127.0.0.13:7777/npcf-bdtpolicycontrol/v1/bdtpolicies/1",
               "{\"bdtPolData\":{\"bdtRefId\":\"ref-1\",\"transfPolicies\":[{\"transPolicyId\":1,\"ratingGroup\":10},"
               "{\"transPolicyId\":2,\"ratingGroup\":11}],\"suppFeat\":\"8\"}}");
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_TRUE(tc, outcome.success);
    ABTS_INT_EQUAL(tc, 2, pcf_bdt_policy_get_num_transfer_policies(policy));
    ABTS_INT_EQUAL(tc, 0, pcf_bdt_policy_get_selected_transfer_policy_id(policy));

    /* 204: no body, the policy that was asked for is selected */
    outcome.calls = 0;
    policy->operation = PCF_BDT_OP_SELECT;
    policy->pending_selected = 2;
    bdt_answer(tc, policy, "PATCH", 204, NULL, NULL);
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_INT_EQUAL(tc, PCF_BDT_OP_SELECT, outcome.operation);
    ABTS_TRUE(tc, outcome.success);
    ABTS_INT_EQUAL(tc, 204, outcome.http_status);
    ABTS_INT_EQUAL(tc, 2, pcf_bdt_policy_get_selected_transfer_policy_id(policy));

    /* 200: the policy as the PCF holds it */
    outcome.calls = 0;
    policy->operation = PCF_BDT_OP_SELECT;
    policy->pending_selected = 1;
    bdt_answer(tc, policy, "PATCH", 200, NULL,
               "{\"bdtPolData\":{\"bdtRefId\":\"ref-1\",\"transfPolicies\":[{\"transPolicyId\":1,\"ratingGroup\":10},"
               "{\"transPolicyId\":2,\"ratingGroup\":11}],\"selTransPolicyId\":1,\"suppFeat\":\"8\"}}");
    ABTS_TRUE(tc, outcome.success);
    ABTS_INT_EQUAL(tc, 1, pcf_bdt_policy_get_selected_transfer_policy_id(policy));

    /* a refusal: the selection stays */
    outcome.calls = 0;
    policy->operation = PCF_BDT_OP_SELECT;
    policy->pending_selected = 2;
    bdt_answer(tc, policy, "PATCH", 403, NULL, "{\"title\":\"Forbidden\",\"status\":403}");
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_TRUE(tc, !outcome.success);
    ABTS_INT_EQUAL(tc, 403, outcome.http_status);
    ABTS_INT_EQUAL(tc, 1, pcf_bdt_policy_get_selected_transfer_policy_id(policy));

    /* the deletion ends the object */
    outcome.calls = 0;
    policy->operation = PCF_BDT_OP_DELETE;
    bdt_answer(tc, policy, "DELETE", 204, NULL, NULL);
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_TRUE(tc, outcome.success);
}

/*
 * TS 29.554 V19.2.1 clause 4.2.5.2: the NF service consumer deletes a BDT policy by sending DELETE for the resource. A consumer that only read a policy
 * that another party made (and that others may use) lets go of its object without that: the object is gone at once and nothing is sent, and if a request
 * of the object waits for its answer the object goes with the answer and the result callback is not called for it.
 */
static void bdt_release_func(abts_case *tc, void *data)
{
    bdt_outcome_t outcome;
    pcf_bdt_policy_t *policy;
    int before = _pcf_bdt_policies_count();

    memset(&outcome, 0, sizeof(outcome));

    /* a policy that was read, with nothing waiting: released at once, and the callback is not called again */
    policy = _pcf_bdt_policy_new(session, PCF_BDT_OP_GET, bdt_callback, &outcome);
    ABTS_PTR_NOTNULL(tc, policy);
    if (!policy) return;
    bdt_answer(tc, policy, "GET", 200, NULL,
               "{\"bdtPolData\":{\"bdtRefId\":\"ref-1\",\"transfPolicies\":[{\"transPolicyId\":1,\"ratingGroup\":10}],\"suppFeat\":\"8\"}}");
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_TRUE(tc, outcome.success);
    ABTS_INT_EQUAL(tc, before + 1, _pcf_bdt_policies_count());
    pcf_bdt_policy_release(policy);
    ABTS_INT_EQUAL(tc, before, _pcf_bdt_policies_count());
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    /* the same object again, and NULL, are ignored */
    pcf_bdt_policy_release(policy);
    pcf_bdt_policy_release(NULL);
    ABTS_INT_EQUAL(tc, before, _pcf_bdt_policies_count());

    /* a policy with a selection that waits for the PCF: kept until the answer, which is not passed on, and then gone */
    outcome.calls = 0;
    policy = _pcf_bdt_policy_new(session, PCF_BDT_OP_CREATE, bdt_callback, &outcome);
    ABTS_PTR_NOTNULL(tc, policy);
    if (!policy) return;
    bdt_answer(tc, policy, "POST", 201, "http://127.0.0.13:7777/npcf-bdtpolicycontrol/v1/bdtpolicies/1",
               "{\"bdtPolData\":{\"bdtRefId\":\"ref-1\",\"transfPolicies\":[{\"transPolicyId\":1,\"ratingGroup\":10},"
               "{\"transPolicyId\":2,\"ratingGroup\":11}],\"suppFeat\":\"8\"}}");
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    policy->operation = PCF_BDT_OP_SELECT;
    policy->pending_selected = 2;
    pcf_bdt_policy_release(policy);
    ABTS_INT_EQUAL(tc, before + 1, _pcf_bdt_policies_count());
    bdt_answer(tc, policy, "PATCH", 204, NULL, NULL);
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_INT_EQUAL(tc, before, _pcf_bdt_policies_count());
}

/*
 * The requests that the PCF sends to the notification server of the library (TS 29.514 V19.8.0 clause 5.5): a client of the library's own POSTs to
 * the notification URI over a loopback connection and the library's event handling is run (CONSUMERS audit O17, O14).
 */
typedef struct http_outcome_s {
    bool done;
    int status;
} http_outcome_t;

static int http_callback(int status, ogs_sbi_response_t *response, void *data)
{
    http_outcome_t *outcome = data;

    outcome->done = true;
    outcome->status = (status == OGS_OK && response) ? response->status : -1;
    if (response) ogs_sbi_response_free(response);
    return OGS_OK;
}

/* Run what an NF runs: the poll set, the timers and the event queue; SBI server events go to the library; until *done or the time is up */
static void run_events(const bool *done, int milliseconds)
{
    ogs_time_t end = ogs_time_now() + ogs_time_from_msec(milliseconds);

    while (!*done && ogs_time_now() < end) {
        ogs_event_t *e = NULL;

        ogs_pollset_poll(ogs_app()->pollset, ogs_time_from_msec(50));
        ogs_timer_mgr_expire(ogs_app()->timer_mgr);
        while (OGS_OK == ogs_queue_trypop(ogs_app()->queue, (void **)&e)) {
            pcf_session_process_event(e);
            ogs_event_free(e);
        }
    }
}

static int post_to(abts_case *tc, ogs_sbi_client_t *client, const char *uri, const char *content)
{
    /* kept for the life of the process: a request that nobody answers ends when its client is removed, after this function has returned */
    static http_outcome_t outcome;
    ogs_sbi_request_t *request = ogs_sbi_request_new();

    memset(&outcome, 0, sizeof(outcome));
    request->h.method = ogs_strdup(OGS_SBI_HTTP_METHOD_POST);
    request->h.uri = ogs_strdup(uri);
    request->h.api.version = ogs_strdup("v1");
    if (content) {
        request->http.content = ogs_strdup(content);
        request->http.content_length = strlen(content);
        ogs_sbi_header_set(request->http.headers, OGS_SBI_CONTENT_TYPE, OGS_SBI_CONTENT_JSON_TYPE);
    }
    ABTS_TRUE(tc, ogs_sbi_client_send_request(client, http_callback, request, &outcome));
    ogs_sbi_request_free(request);
    run_events(&outcome.done, 5000);
    ABTS_TRUE(tc, outcome.done);
    return outcome.status;
}

static void server_requests_func(abts_case *tc, void *data)
{
    static const char *notification = "{\"evSubsUri\":\"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42/events-subscription\","
        "\"evNotifs\":[{\"event\":\"QOS_NOTIF\"}]}";
    ue_network_identifier_t ue;
    ogs_sockaddr_t *address = NULL;
    pcf_app_session_t *sess;
    ogs_sbi_client_t *client;
    outcome_t outcome;
    char *uri = NULL;
    const char *url;
    unsigned int port = 0;
    int i, found = 0;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "10.45.0.2", 0, 0));
    memset(&ue, 0, sizeof(ue));
    ue.address = address;
    memset(&outcome, 0, sizeof(outcome));
    outcome.retry_after = -1;
    sess = _pcf_app_session_new(session, &ue, PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF, counting_callback, &outcome, NULL, NULL);
    ogs_freeaddrinfo(address);
    ogs_assert(sess);
    sess->pcf_app_session_id = ogs_strdup("42");
    sess->result.callback = result_callback;
    sess->result.user_data = &outcome;

    /* the notification URI is that of the notification server that the library starts for the PCF session (plain HTTP: the configuration of an NF sets this) */
    ogs_sbi_self()->tls.server.scheme = OpenAPI_uri_scheme_http;
    url = _pcf_app_session_get_notif_url(sess);
    ABTS_PTR_NOTNULL(tc, url);
    if (!url) { _pcf_app_session_free(sess); return; }
    for (i = 0; url[i]; i++)
        if (url[i] == ':' && url[i + 1] >= '0' && url[i + 1] <= '9') { port = (unsigned int)atoi(url + i + 1); found = 1; }
    ABTS_TRUE(tc, found);
    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "127.0.0.1", port, 0));
    client = ogs_sbi_client_add(OpenAPI_uri_scheme_http, NULL, 0, address, NULL);
    ogs_freeaddrinfo(address);
    ABTS_PTR_NOTNULL(tc, client);
    if (!client) { _pcf_app_session_free(sess); return; }

    /* a notification: 204 and the callbacks of the events (clause 5.5.2) */
    uri = ogs_msprintf("%s/notify", url);
    ABTS_INT_EQUAL(tc, 204, post_to(tc, client, uri, notification));
    ABTS_INT_EQUAL(tc, EVENT_BIT(OpenAPI_npcf_af_event_QOS_NOTIF), outcome.notifications);
    /* a body that is not valid is refused with 4xx (clause 5.5.2.3.1, TS 29.500 table 5.2.7.1-1) */
    ABTS_INT_EQUAL(tc, 400, post_to(tc, client, uri, "not json"));
    ABTS_INT_EQUAL(tc, 400, post_to(tc, client, uri, "{\"evNotifs\":[{\"event\":\"NO_SUCH_EVENT\"}]}"));
    ogs_free(uri);
    /* another operation of the notification URI is refused */
    uri = ogs_msprintf("%s/other", url);
    ABTS_INT_EQUAL(tc, 400, post_to(tc, client, uri, notification));
    ogs_free(uri);

    /* the termination request (clause 5.5.3): 204, the application is told with the cause, and the library deletes the context in the PCF */
    outcome.calls = 0;
    uri = ogs_msprintf("%s/terminate", url);
    ABTS_INT_EQUAL(tc, 204, post_to(tc, client, uri, "{\"resUri\":\"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42\","
                                    "\"termCause\":\"PDU_SESSION_TERMINATION\"}"));
    ogs_free(uri);
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_INT_EQUAL(tc, PCF_APP_SESSION_OP_TERMINATED, outcome.operation);
    ABTS_STR_EQUAL(tc, "PDU_SESSION_TERMINATION", outcome.termination_cause);
    /* the request to delete goes to a PCF that is not there: it fails and the object is released by the library */
    {
        bool released = false;
        ogs_time_t end = ogs_time_now() + ogs_time_from_msec(3000);

        while (!released && ogs_time_now() < end) {
            bool never = false;
            pcf_app_session_t *held = NULL;

            run_events(&never, 100);
            ogs_list_for_each(&session->pcf_app_sessions, held)
                if (held == sess) break;
            released = held == NULL;
        }
        ABTS_TRUE(tc, released);
    }
}

/*
 * TS 29.501 V19.5.0 clause 4.4.3: the callback URI is an absolute URI with an authority, "host is either an FQDN or an IP address"; an IPv6 address is
 * written in brackets (RFC 3986 clause 3.2.2). The notification server of a PCF session with an IPv6 address listens on the address that reaches it.
 */
static void notif_url_ipv6_func(abts_case *tc, void *data)
{
    ue_network_identifier_t ue;
    ogs_sockaddr_t *address = NULL;
    pcf_session_t *session6;
    pcf_app_session_t *sess;
    const char *url;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "::1", 7777, 0));
    session6 = pcf_session_new(address);
    ogs_freeaddrinfo(address);
    ABTS_PTR_NOTNULL(tc, session6);
    if (!session6) return;
    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "2001:db8:cafe::2", 0, 0));
    memset(&ue, 0, sizeof(ue));
    ue.address = address;
    sess = _pcf_app_session_new(session6, &ue, PCF_APP_SESSION_EVENT_TYPE_NONE, notification_callback, NULL, NULL, NULL);
    ogs_freeaddrinfo(address);
    ogs_assert(sess);
    ogs_sbi_self()->tls.server.scheme = OpenAPI_uri_scheme_http;
    url = _pcf_app_session_get_notif_url(sess);
    ABTS_PTR_NOTNULL(tc, url);
    if (url) {
        ABTS_TRUE(tc, !strncmp(url, "http://[::1]:", 13));
        ABTS_TRUE(tc, strstr(url, "/npcf-policyauthorization/v1/app-session-instance/") != NULL);
    }
    pcf_session_free(session6);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

/*
 * ---- QoS monitoring of the data rate and of the congestion information: TS 29.514 V19.8.0 clauses 4.2.2.23.1 and 4.2.5.14, table 5.8-1 feature 61 ----
 */

/* The entry of "events" of the JSON for QOS_MONITORING with the QoS monitoring parameter type (NULL: none given) and the notification method */
static cJSON *qm_event(cJSON *json, const char *type, const char *method)
{
    cJSON *req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
    cJSON *ev_subsc = req_data ? cJSON_GetObjectItemCaseSensitive(req_data, "evSubsc") : NULL;
    cJSON *events = ev_subsc ? cJSON_GetObjectItemCaseSensitive(ev_subsc, "events") : NULL;
    cJSON *event;

    cJSON_ArrayForEach(event, events) {
        const char *name = string_of(event, "event"), *t = string_of(event, "qosMonParamType"), *m = string_of(event, "notifMethod");

        if (!name || strcmp(name, "QOS_MONITORING")) continue;
        if ((type ? (t && !strcmp(t, type)) : !t) && m && !strcmp(m, method)) return event;
    }
    return NULL;
}

static int qm_events(cJSON *json)
{
    return event_count(json, "QOS_MONITORING");
}

static bool number_is(cJSON *object, const char *key, int value)
{
    cJSON *item = object ? cJSON_GetObjectItemCaseSensitive(object, key) : NULL;

    return cJSON_IsNumber(item) && item->valueint == value;
}

static bool absent(cJSON *object, const char *key)
{
    return object && cJSON_GetObjectItemCaseSensitive(object, key) == NULL;
}

static cJSON *qm_info(cJSON *json, const char *key)
{
    cJSON *req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
    cJSON *ev_subsc = req_data ? cJSON_GetObjectItemCaseSensitive(req_data, "evSubsc") : NULL;

    return ev_subsc ? cJSON_GetObjectItemCaseSensitive(ev_subsc, key) : NULL;
}

static int qm_params_have(cJSON *json, const char *value)
{
    cJSON *params = qm_info(json, "reqQosMonParams"), *param;
    int found = 0;

    cJSON_ArrayForEach(param, params)
        if (cJSON_IsString(param) && !strcmp(param->valuestring, value)) found++;
    return found;
}

static int qm_params_have_top(cJSON *json, const char *value)
{
    cJSON *params = cJSON_GetObjectItemCaseSensitive(json, "reqQosMonParams"), *param;
    int found = 0;

    cJSON_ArrayForEach(param, params)
        if (cJSON_IsString(param) && !strcmp(param->valuestring, value)) found++;
    return found;
}

static ogs_sbi_request_t *qm_create_request(pcf_app_session_t *sess, const pcf_qos_monitoring_request_t *qm, int events)
{
    pcf_app_session_options_t options;

    memset(&options, 0, sizeof(options));
    options.events = events;
    options.qos_monitoring = qm;
    return pcf_policyauthorization_request_create(sess, NULL, &options);
}

/*
 * Clause 4.2.2.23.1: an entry of events for each type of QoS monitoring parameter and notification method, with qosMonParamType (also for the
 * packet delay, TS 29.514 clause 4.2.2.23.1 with EnQoSMon), the requested parameters of all the types in reqQosMonParams, and the thresholds in qosMon, congestMon and qosMonDatRate for the
 * event detection and the directions that are monitored. The QOS_MONITORING event of the mask does not make a second entry.
 */
static void qosmon_request_func(abts_case *tc, void *data)
{
    pcf_qos_monitoring_param_t p[3];
    pcf_qos_monitoring_request_t qm = { p, 3 };
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING);
    ogs_sbi_request_t *request;
    cJSON *json, *event, *info;

    pcf_qos_monitoring_param_init(&p[0], PCF_QOS_MONITORING_PACKET_DELAY);
    p[0].dl = p[0].ul = true;
    p[0].event_detection = p[0].periodic = true;
    p[0].wait_time = 2;
    p[0].rep_period = 5;
    p[0].thresh_dl = 40;
    p[0].thresh_ul = 50;
    p[0].thresh_rp = 99;                /* the round trip is not monitored: not sent */
    pcf_qos_monitoring_param_init(&p[1], PCF_QOS_MONITORING_DATA_RATE);
    p[1].dl = p[1].ul = true;
    p[1].event_detection = true;
    p[1].wait_time = 1;
    p[1].rate_thresh_dl = "100 Kbps";
    p[1].rate_thresh_ul = "2 Mbps";
    pcf_qos_monitoring_param_init(&p[2], PCF_QOS_MONITORING_CONGESTION);
    p[2].dl = true;
    p[2].event_detection = true;
    p[2].thresh_dl = 30;
    p[2].thresh_ul = 40;                /* the uplink is not monitored: not sent */

    request = qm_create_request(sess, &qm, PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING);
    json = content_of(tc, request);
    ABTS_INT_EQUAL(tc, 4, qm_events(json));

    event = qm_event(json, "PACKET_DELAY", "EVENT_DETECTION");
    ABTS_PTR_NOTNULL(tc, event);
    if (event) {
        ABTS_TRUE(tc, number_is(event, "waitTime", 2) && number_is(event, "repPeriod", 5));
    }
    event = qm_event(json, "PACKET_DELAY", "PERIODIC");
    ABTS_PTR_NOTNULL(tc, event);
    if (event) {
        ABTS_TRUE(tc, number_is(event, "repPeriod", 5) && absent(event, "waitTime"));
    }
    event = qm_event(json, "DATA_RATE", "EVENT_DETECTION");
    ABTS_PTR_NOTNULL(tc, event);
    if (event) {
        ABTS_TRUE(tc, number_is(event, "waitTime", 1) && absent(event, "repPeriod"));
    }
    event = qm_event(json, "CONGESTION", "EVENT_DETECTION");
    ABTS_PTR_NOTNULL(tc, event);
    if (event) {
        ABTS_TRUE(tc, absent(event, "waitTime") && absent(event, "repPeriod"));
    }

    ABTS_INT_EQUAL(tc, 1, qm_params_have(json, "DOWNLINK"));
    ABTS_INT_EQUAL(tc, 1, qm_params_have(json, "UPLINK"));
    ABTS_INT_EQUAL(tc, 0, qm_params_have(json, "ROUND_TRIP"));
    ABTS_INT_EQUAL(tc, 1, qm_params_have(json, "DOWNLINK_DATA_RATE"));
    ABTS_INT_EQUAL(tc, 1, qm_params_have(json, "UPLINK_DATA_RATE"));
    ABTS_INT_EQUAL(tc, 1, qm_params_have(json, "DOWNLINK_CONGESTION"));
    ABTS_INT_EQUAL(tc, 0, qm_params_have(json, "UPLINK_CONGESTION"));

    info = qm_info(json, "qosMon");
    ABTS_PTR_NOTNULL(tc, info);
    ABTS_TRUE(tc, number_is(info, "repThreshDl", 40) && number_is(info, "repThreshUl", 50) && absent(info, "repThreshRp"));
    info = qm_info(json, "qosMonDatRate");
    ABTS_PTR_NOTNULL(tc, info);
    if (info) {
        ABTS_STR_EQUAL(tc, "100 Kbps", string_of(info, "repThreshDatRateDl") ? string_of(info, "repThreshDatRateDl") : "");
        ABTS_STR_EQUAL(tc, "2 Mbps", string_of(info, "repThreshDatRateUl") ? string_of(info, "repThreshDatRateUl") : "");
    }
    info = qm_info(json, "congestMon");
    ABTS_PTR_NOTNULL(tc, info);
    ABTS_TRUE(tc, number_is(info, "conThreshDl", 30) && absent(info, "conThreshUl"));
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);

    /* the application session context that the library keeps (the request is sent again in the update of the subscription) holds it as well */
    ABTS_PTR_NOTNULL(tc, sess->pcf_app_session_context_requested);
    if (sess->pcf_app_session_context_requested && sess->pcf_app_session_context_requested->asc_req_data &&
            sess->pcf_app_session_context_requested->asc_req_data->ev_subsc) {
        OpenAPI_events_subsc_req_data_t *held = sess->pcf_app_session_context_requested->asc_req_data->ev_subsc;

        ABTS_INT_EQUAL(tc, 4, held->events ? (int)held->events->count : 0);
        ABTS_PTR_NOTNULL(tc, held->qos_mon_dat_rate);
        ABTS_PTR_NOTNULL(tc, held->congest_mon);
    }
    _pcf_app_session_free(sess);
}

/* Without the event detection no thresholds are sent; the periodic entry of a type has no waiting time; congestion is not periodic */
static void qosmon_methods_func(abts_case *tc, void *data)
{
    pcf_qos_monitoring_param_t p[2];
    pcf_qos_monitoring_request_t qm = { p, 2 };
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    ogs_sbi_request_t *request;
    cJSON *json, *event;

    pcf_qos_monitoring_param_init(&p[0], PCF_QOS_MONITORING_DATA_RATE);
    p[0].ul = true;
    p[0].periodic = true;
    p[0].rep_period = 1;
    p[0].wait_time = 3;                 /* the waiting time is the one of the event detection: not sent */
    p[0].rate_thresh_ul = "1 Mbps";     /* the thresholds are those of the event detection: not sent */
    pcf_qos_monitoring_param_init(&p[1], PCF_QOS_MONITORING_PACKET_DELAY);
    p[1].rt = true;
    p[1].event_detection = true;
    p[1].thresh_rp = 80;

    request = qm_create_request(sess, &qm, PCF_APP_SESSION_EVENT_TYPE_NONE);
    json = content_of(tc, request);
    ABTS_INT_EQUAL(tc, 2, qm_events(json));
    event = qm_event(json, "DATA_RATE", "PERIODIC");
    ABTS_PTR_NOTNULL(tc, event);
    if (event) {
        ABTS_TRUE(tc, number_is(event, "repPeriod", 1) && absent(event, "waitTime"));
    }
    ABTS_PTR_NOTNULL(tc, qm_event(json, "PACKET_DELAY", "EVENT_DETECTION"));
    ABTS_TRUE(tc, qm_info(json, "qosMonDatRate") == NULL);
    ABTS_TRUE(tc, qm_info(json, "congestMon") == NULL);
    ABTS_INT_EQUAL(tc, 1, qm_params_have(json, "UPLINK_DATA_RATE"));
    ABTS_INT_EQUAL(tc, 1, qm_params_have(json, "ROUND_TRIP"));
    {
        cJSON *info = qm_info(json, "qosMon");

        ABTS_PTR_NOTNULL(tc, info);
        ABTS_TRUE(tc, number_is(info, "repThreshRp", 80));
    }
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    _pcf_app_session_free(sess);
}

/* A request that is not valid is refused, with nothing sent and no object made */
static void qosmon_invalid_func(abts_case *tc, void *data)
{
    pcf_qos_monitoring_param_t p[4];
    pcf_qos_monitoring_request_t qm;
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    pcf_app_session_options_t options;
    OpenAPI_events_subsc_req_data_t subsc, built;
    ogs_sockaddr_t *ue_address = NULL;
    ue_network_identifier_t ue;
    char what[96];
    int sessions_before = (int)ogs_list_count(&session->pcf_app_sessions);
    int i;

    for (i = 0; i < 4; i++) {
        pcf_qos_monitoring_param_init(&p[i], PCF_QOS_MONITORING_DATA_RATE);
        p[i].dl = true;
        p[i].event_detection = true;
    }
    memset(&options, 0, sizeof(options));
    options.qos_monitoring = &qm;
    memset(&ue, 0, sizeof(ue));
    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue_address, AF_UNSPEC, "10.45.0.9", 0, 0));
    ue.address = ue_address;

#define REFUSED(tc_, what_) \
    do { \
        qm.params = p; \
        ABTS_TRUE(tc, (pcf_policyauthorization_request_create(sess, NULL, &options)) == NULL); \
        ABTS_TRUE(tc, !pcf_session_create_app_session_with_options(session, &ue, &options, NULL, notification_callback, NULL, result_callback, NULL)); \
        memset(&built, 0, sizeof(built)); \
        built.events = OpenAPI_list_create(); \
        ABTS_TRUE(tc, !pcf_qos_monitoring_build(&qm, &built, what, sizeof(what))); \
        ABTS_TRUE(tc, strstr(what, what_) != NULL); \
        pcf_qos_monitoring_release(&built); \
    } while (0)

    qm.num_params = 0;
    REFUSED(tc, "1 to 3");
    qm.num_params = 4;
    REFUSED(tc, "1 to 3");
    qm.num_params = 2;
    REFUSED(tc, "twice");                       /* the same type twice */
    p[1].type = PCF_QOS_MONITORING_CONGESTION;
    p[0].dl = false;
    REFUSED(tc, "direction");
    p[0].dl = true;
    p[0].event_detection = false;
    REFUSED(tc, "notification method");
    p[0].event_detection = true;
    p[0].rt = true;
    REFUSED(tc, "round trip");                  /* the round trip is for the packet delay */
    p[0].rt = false;
    p[1].event_detection = false;
    p[1].periodic = true;
    p[1].rep_period = 5;
    REFUSED(tc, "EVENT_DETECTION only");        /* congestion information is not periodic (clause 4.2.2.23.1 note 2) */
    p[1].periodic = false;
    p[1].event_detection = true;
    p[0].periodic = true;
    REFUSED(tc, "repPeriod");                   /* a periodic report needs its period */
    p[0].periodic = false;
    p[0].rate_thresh_dl = "fast";
    REFUSED(tc, "BitRate");
    p[0].rate_thresh_dl = NULL;
    p[0].type = PCF_QOS_MONITORING_NONE;
    REFUSED(tc, "unknown");
    p[0].type = PCF_QOS_MONITORING_DATA_RATE;

    /* what is valid is made, but not together with QoS monitoring that the application made itself */
    qm.params = p;
    ABTS_TRUE(tc, pcf_qos_monitoring_build(&qm, (memset(&built, 0, sizeof(built)), built.events = OpenAPI_list_create(), &built), what, sizeof(what)));
    ABTS_INT_EQUAL(tc, 2, (int)built.events->count);
    ABTS_TRUE(tc, pcf_qos_monitoring_given(&built));
    pcf_qos_monitoring_release(&built);
    memset(&subsc, 0, sizeof(subsc));
    subsc.events = OpenAPI_list_create();
    ABTS_TRUE(tc, !pcf_qos_monitoring_given(&subsc));
    subsc.is_avrg_wndw = true;
    ABTS_TRUE(tc, pcf_qos_monitoring_given(&subsc));
    options.events_subscription = &subsc;
    ABTS_TRUE(tc, (pcf_policyauthorization_request_create(sess, NULL, &options)) == NULL);
    ABTS_TRUE(tc, !pcf_session_create_app_session_with_options(session, &ue, &options, NULL, notification_callback, NULL, result_callback, NULL));
    OpenAPI_list_free(subsc.events);
#undef REFUSED

    ABTS_INT_EQUAL(tc, sessions_before, (int)ogs_list_count(&session->pcf_app_sessions));
    ogs_freeaddrinfo(ue_address);
    _pcf_app_session_free(sess);
}

/*
 * Table 5.8-1: EnQoSMon (61) needs QoSMonitoring (16) and both are offered; its attributes are sent only if it is supported: the
 * congestion and data rate values of reqQosMonParams and of qosMonParamType, the thresholds, avrgWndw; EnQoSMon_v2 (80) is not offered.
 */
static void qosmon_gate_func(abts_case *tc, void *data)
{
    const uint64_t no61 = PCF_LIB_FEATURES & ~((uint64_t)1 << (61 - 1));
    pcf_qos_monitoring_param_t p[3];
    pcf_qos_monitoring_request_t qm = { p, 3 };
    OpenAPI_events_subsc_req_data_t built, *subsc;
    OpenAPI_af_event_subscription_t *event;
    OpenAPI_qos_monitoring_information_t info;
    char what[96];

    ABTS_TRUE(tc, (PCF_LIB_FEATURES & ((uint64_t)1 << (61 - 1))) != 0);
    ABTS_TRUE(tc, (PCF_LIB_FEATURES & ((uint64_t)1 << (16 - 1))) != 0 && (PCF_LIB_FEATURES & ((uint64_t)1 << (44 - 1))) != 0);
    ABTS_TRUE(tc, (PCF_LIB_FEATURES_HI & 1) == 0 && (PCF_LIB_FEATURES & ((uint64_t)1 << (63 - 1))) != 0);

    /* all three types, as the library makes them */
    pcf_qos_monitoring_param_init(&p[0], PCF_QOS_MONITORING_PACKET_DELAY);
    p[0].dl = true;
    p[0].event_detection = true;
    pcf_qos_monitoring_param_init(&p[1], PCF_QOS_MONITORING_DATA_RATE);
    p[1].dl = true;
    p[1].event_detection = true;
    p[1].rate_thresh_dl = "1 Mbps";
    pcf_qos_monitoring_param_init(&p[2], PCF_QOS_MONITORING_CONGESTION);
    p[2].ul = true;
    p[2].event_detection = true;
    p[2].thresh_ul = 10;
    memset(&built, 0, sizeof(built));
    built.events = OpenAPI_list_create();
    ABTS_TRUE(tc, pcf_qos_monitoring_build(&qm, &built, what, sizeof(what)));
    ABTS_TRUE(tc, pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING, &built, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    /* QoSMonitoring alone (the library of before feature 61) is not enough */
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING, &built, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, strstr(what, "feature 61") != NULL);
    pcf_qos_monitoring_release(&built);
    /* the packet delay alone carries the qosMonParamType too (table 5.6.2.10-1): feature 61 */
    qm.num_params = 1;
    memset(&built, 0, sizeof(built));
    built.events = OpenAPI_list_create();
    ABTS_TRUE(tc, pcf_qos_monitoring_build(&qm, &built, what, sizeof(what)));
    ABTS_TRUE(tc, pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING, &built, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING, &built, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING, &built, no61 & ~((uint64_t)1 << (16 - 1)), PCF_LIB_FEATURES_HI,
                what, sizeof(what)));
    pcf_qos_monitoring_release(&built);

    /* each attribute on its own */
    subsc = subsc_new(1, (OpenAPI_npcf_af_event_e[]){OpenAPI_npcf_af_event_QOS_MONITORING});
    event = subsc->events->first->data;
    subsc->req_qos_mon_params = OpenAPI_list_create();
    OpenAPI_list_add(subsc->req_qos_mon_params, (void *)(intptr_t)OpenAPI_requested_qos_monitoring_parameter_DOWNLINK);
    ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    OpenAPI_list_add(subsc->req_qos_mon_params, (void *)(intptr_t)OpenAPI_requested_qos_monitoring_parameter_UPLINK_CONGESTION);
    ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, strstr(what, "UPLINK_CONGESTION") != NULL);
    OpenAPI_list_add(subsc->req_qos_mon_params, (void *)(intptr_t)OpenAPI_requested_qos_monitoring_parameter_DOWNLINK_AVAILABLE_BITRATE);
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, strstr(what, "feature 80") != NULL);
    OpenAPI_list_free(subsc->req_qos_mon_params);
    subsc->req_qos_mon_params = NULL;

    event->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_DATA_RATE;
    ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    event->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_AVAILABLE_BITRATE;
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    event->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_NULL;

    /* the thresholds of the features, in any of the information objects */
    memset(&info, 0, sizeof(info));
    subsc->qos_mon = &info;
    info.rep_thresh_dat_rate_dl = (char *)"1 Mbps";
    ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    info.rep_thresh_dat_rate_dl = NULL;
    info.is_con_thresh_ul = true;
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    info.is_con_thresh_ul = false;
    info.is_rep_thresh_dl = true;   /* a delay threshold is of QoSMonitoring */
    ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    info.avl_bitrate_dl_thrs = OpenAPI_list_create();
    OpenAPI_list_add(info.avl_bitrate_dl_thrs, (void *)"1 Mbps");
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, strstr(what, "feature 80") != NULL);
    OpenAPI_list_free(info.avl_bitrate_dl_thrs);
    info.avl_bitrate_dl_thrs = NULL;    /* info is used again below as pdvMon: it must not keep the released list */
    subsc->qos_mon = NULL;

    /* averaging window of the data rate: EnQoSMon */
    subsc->is_avrg_wndw = true;
    ABTS_TRUE(tc, pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    subsc->is_avrg_wndw = false;

    /* what feature 61 also covers, and the library does not deliver, is refused although the feature is offered */
    subsc->pdv_mon = &info;
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, strstr(what, "pdvMon") != NULL);
    subsc->pdv_mon = NULL;
    subsc->is_direct_notif_ind = true;
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, strstr(what, "directNotifInd") != NULL);
    subsc->is_direct_notif_ind = false;
    event->event = OpenAPI_npcf_af_event_PACK_DEL_VAR;
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    event->event = OpenAPI_npcf_af_event_RT_DELAY_TWO_QOS_FLOWS;
    ABTS_TRUE(tc, !pcf_events_subscription_allowed(0, subsc, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, strstr(what, "RT_DELAY_TWO_QOS_FLOWS") != NULL);
    subsc_free(subsc);

    /* the offer in the create request: the features of the library as a hexadecimal string */
    ABTS_TRUE(tc, (pcf_app_session_get_features(NULL) | PCF_LIB_FEATURES) == PCF_LIB_FEATURES);
}

/*
 * Clause 4.2.6.2: the PUT request has an entry for each type of QoS monitoring and notification method, and the requested parameters of the
 * subscriptions are all kept; an entry that is subscribed again replaces itself.
 */
static void qosmon_merge_func(abts_case *tc, void *data)
{
    pcf_qos_monitoring_param_t p;
    pcf_qos_monitoring_request_t qm = { &p, 1 };
    pcf_app_session_options_t options;
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    OpenAPI_events_subsc_req_data_t built;
    ogs_sbi_request_t *request;
    cJSON *json;
    char what[96];

    memset(&options, 0, sizeof(options));
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    if (request) ogs_sbi_request_free(request);
    sess->pcf_app_session_id = ogs_strdup("42");

#define SUBSCRIBE(expected) \
    do { \
        memset(&built, 0, sizeof(built)); \
        built.events = OpenAPI_list_create(); \
        ABTS_TRUE(tc, pcf_qos_monitoring_build(&qm, &built, what, sizeof(what))); \
        ABTS_INT_EQUAL(tc, expected, merge_event_subsc_to_app_session_context(sess, &built)); \
        pcf_qos_monitoring_release(&built); \
    } while (0)

    pcf_qos_monitoring_param_init(&p, PCF_QOS_MONITORING_PACKET_DELAY);
    p.dl = true;
    p.event_detection = true;
    p.thresh_dl = 20;
    SUBSCRIBE(2);                                       /* the event and the details */
    ABTS_INT_EQUAL(tc, 1, put_events(tc, sess));
    pcf_qos_monitoring_param_init(&p, PCF_QOS_MONITORING_DATA_RATE);
    p.ul = true;
    p.event_detection = true;
    p.rate_thresh_ul = "1 Mbps";
    SUBSCRIBE(2);                                       /* a second entry of the same event, for the data rate */
    ABTS_INT_EQUAL(tc, 2, put_events(tc, sess));
    pcf_qos_monitoring_param_init(&p, PCF_QOS_MONITORING_PACKET_DELAY);
    p.dl = true;
    p.periodic = true;
    p.rep_period = 3;
    SUBSCRIBE(2);                                       /* another notification method of the packet delay */
    ABTS_INT_EQUAL(tc, 3, put_events(tc, sess));
    pcf_qos_monitoring_param_init(&p, PCF_QOS_MONITORING_DATA_RATE);
    p.ul = true;
    p.event_detection = true;
    p.rate_thresh_ul = "2 Mbps";
    SUBSCRIBE(1);                                       /* the entry of the data rate again: the entry is the same, the details (a new threshold) are taken */
    ABTS_INT_EQUAL(tc, 3, put_events(tc, sess));

    request = pcf_policyauthorization_req_subscribe_event(sess);
    json = content_of(tc, request);
    ABTS_INT_EQUAL(tc, 1, qm_params_have_top(json, "DOWNLINK"));
    ABTS_INT_EQUAL(tc, 1, qm_params_have_top(json, "UPLINK_DATA_RATE"));
    {
        cJSON *info = cJSON_GetObjectItemCaseSensitive(json, "qosMonDatRate");

        ABTS_PTR_NOTNULL(tc, info);
        if (info) ABTS_STR_EQUAL(tc, "2 Mbps", string_of(info, "repThreshDatRateUl") ? string_of(info, "repThreshDatRateUl") : "");
        info = cJSON_GetObjectItemCaseSensitive(json, "qosMon");
        ABTS_PTR_NOTNULL(tc, info);
        ABTS_TRUE(tc, number_is(info, "repThreshDl", 20));
    }
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
#undef SUBSCRIBE

    /* the events that the application gave in its own list are all made: the replacement is of the entries made from the mask only */
    {
        pcf_app_session_t *other = app_session_new("10.45.0.3", PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING);
        OpenAPI_events_subsc_req_data_t *subsc = subsc_new(2, (OpenAPI_npcf_af_event_e[]){OpenAPI_npcf_af_event_QOS_MONITORING, OpenAPI_npcf_af_event_QOS_MONITORING});

        ((OpenAPI_af_event_subscription_t *)subsc->events->last->data)->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_DATA_RATE;
        memset(&options, 0, sizeof(options));
        options.events = PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING;
        options.events_subscription = subsc;
        request = pcf_policyauthorization_request_create(other, NULL, &options);
        json = content_of(tc, request);
        ABTS_INT_EQUAL(tc, 2, qm_events(json));
        if (json) cJSON_Delete(json);
        if (request) ogs_sbi_request_free(request);
        subsc_free(subsc);
        _pcf_app_session_free(other);
    }
    _pcf_app_session_free(sess);
}

typedef struct qm_seen_s {
    int calls;
    int raw_calls;
    pcf_qos_monitoring_type_t type[8];
    int ul_delay[8], dl_delay[8], rt_delay[8], num_delays[8];
    int pdmf[8];
    char ul_rate[8][32], dl_rate[8][32];
    uint64_t ul_bps[8], dl_bps[8];
    int ul_con[8], dl_con[8], num_con[8];
    bool flows[8];
} qm_seen_t;

static void qm_callback(pcf_app_session_t *app_session, const pcf_qos_monitoring_report_t *report, void *user_data)
{
    qm_seen_t *seen = user_data;
    int i = seen->calls++;

    if (i >= 8) return;
    seen->type[i] = report->type;
    seen->num_delays[i] = report->num_ul_delays + report->num_dl_delays + report->num_rt_delays;
    seen->ul_delay[i] = report->num_ul_delays ? report->ul_delays[0] : -1;
    seen->dl_delay[i] = report->num_dl_delays ? report->dl_delays[0] : -1;
    seen->rt_delay[i] = report->num_rt_delays ? report->rt_delays[0] : -1;
    seen->pdmf[i] = report->has_pdmf ? report->pdmf + 1 : 0;
    snprintf(seen->ul_rate[i], sizeof(seen->ul_rate[i]), "%s", report->ul_data_rate ? report->ul_data_rate : "");
    snprintf(seen->dl_rate[i], sizeof(seen->dl_rate[i]), "%s", report->dl_data_rate ? report->dl_data_rate : "");
    seen->ul_bps[i] = report->ul_data_rate_bps;
    seen->dl_bps[i] = report->dl_data_rate_bps;
    seen->num_con[i] = report->num_ul_con_info + report->num_dl_con_info;
    seen->ul_con[i] = report->num_ul_con_info ? report->ul_con_info[0] : -1;
    seen->dl_con[i] = report->num_dl_con_info ? report->dl_con_info[0] : -1;
    seen->flows[i] = report->flows != NULL;
}

static bool qm_raw_callback(pcf_app_session_t *app_session, const OpenAPI_events_notification_t *notifications, void *user_data)
{
    ((qm_seen_t *)user_data)->raw_calls++;
    return true;
}

static void qm_notify(abts_case *tc, pcf_app_session_t *sess, const char *json_text)
{
    cJSON *json = cJSON_Parse(json_text);
    OpenAPI_events_notification_t *notifications = json ? OpenAPI_events_notification_parseFromJSON(json) : NULL;

    ABTS_PTR_NOTNULL(tc, notifications);
    if (notifications) {
        _pcf_app_session_notifications_callback_call(sess, notifications);
        OpenAPI_events_notification_free(notifications);
    }
    if (json) cJSON_Delete(json);
}

/*
 * Clause 4.2.5.14: the qosMonReports, the qosMonDatRateReps and the congestReports of a notification of QOS_MONITORING are given to the callback, an
 * entry at a time, with the attributes of its own type: the data rate as the BitRate of the PCF and in bits per second, the congestion information as
 * the array of the PCF, the delays and the failure indicator of the packet delay.
 */
static void qosmon_report_func(abts_case *tc, void *data)
{
    qm_seen_t seen;
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING);
    pcf_app_session_t *plain = app_session_new("10.45.0.3", PCF_APP_SESSION_EVENT_TYPE_NONE);

    memset(&seen, 0, sizeof(seen));
    sess->qos_monitoring.callback = qm_callback;
    sess->qos_monitoring.user_data = &seen;
    ogs_list_init(&sess->pcf_event_notifications);
    _pcf_app_session_add_event_notification(sess, PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING, qm_raw_callback, &seen);

    /* the three kinds in one notification, in the order of the data type: delays, data rate, congestion */
    qm_notify(tc, sess,
        "{\"evSubsUri\":\"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42/events-subscription\",\"evNotifs\":[{\"event\":\"QOS_MONITORING\"}],"
        "\"qosMonReports\":[{\"ulDelays\":[12],\"dlDelays\":[20],\"rtDelays\":[33]},{\"pdmf\":true}],"
        "\"qosMonDatRateReps\":[{\"flows\":[{\"medCompN\":1}],\"ulDataRate\":\"1.5 Mbps\",\"dlDataRate\":\"250 Kbps\"}],"
        "\"congestReports\":[{\"ulConInfo\":[40],\"dlConInfo\":[7]}]}");
    ABTS_INT_EQUAL(tc, 1, seen.raw_calls);
    ABTS_INT_EQUAL(tc, 4, seen.calls);
    if (seen.calls == 4) {
        ABTS_INT_EQUAL(tc, PCF_QOS_MONITORING_PACKET_DELAY, seen.type[0]);
        ABTS_TRUE(tc, seen.ul_delay[0] == 12 && seen.dl_delay[0] == 20 && seen.rt_delay[0] == 33 && seen.pdmf[0] == 0 && !seen.flows[0]);
        ABTS_INT_EQUAL(tc, PCF_QOS_MONITORING_PACKET_DELAY, seen.type[1]);
        ABTS_TRUE(tc, seen.num_delays[1] == 0 && seen.pdmf[1] == 2);
        ABTS_INT_EQUAL(tc, PCF_QOS_MONITORING_DATA_RATE, seen.type[2]);
        ABTS_STR_EQUAL(tc, "1.5 Mbps", seen.ul_rate[2]);
        ABTS_STR_EQUAL(tc, "250 Kbps", seen.dl_rate[2]);
        ABTS_TRUE(tc, seen.ul_bps[2] == 1500000 && seen.dl_bps[2] == 250000 && seen.flows[2]);
        ABTS_INT_EQUAL(tc, PCF_QOS_MONITORING_CONGESTION, seen.type[3]);
        ABTS_TRUE(tc, seen.ul_con[3] == 40 && seen.dl_con[3] == 7 && seen.num_con[3] == 2);
    }

    /* a report of one direction; the attributes of another type in it are not those of its array; an entry without any is not given */
    memset(&seen, 0, sizeof(seen));
    qm_notify(tc, sess,
        "{\"evSubsUri\":\"http://127.0.0.13:7777/e\",\"evNotifs\":[{\"event\":\"QOS_MONITORING\"}],"
        "\"qosMonDatRateReps\":[{\"dlDataRate\":\"1 Gbps\",\"ulDelays\":[5],\"ulConInfo\":[9]},{\"ulDelays\":[5]}],"
        "\"congestReports\":[{\"dlConInfo\":[0],\"dlDataRate\":\"1 Gbps\"}]}");
    ABTS_INT_EQUAL(tc, 2, seen.calls);
    if (seen.calls == 2) {
        ABTS_TRUE(tc, seen.type[0] == PCF_QOS_MONITORING_DATA_RATE && seen.num_delays[0] == 0 && seen.num_con[0] == 0 && seen.ul_rate[0][0] == 0);
        ABTS_TRUE(tc, seen.dl_bps[0] == 1000000000ULL && seen.ul_bps[0] == 0);
        ABTS_TRUE(tc, seen.type[1] == PCF_QOS_MONITORING_CONGESTION && seen.dl_con[1] == 0 && seen.ul_con[1] == -1 && seen.dl_rate[1][0] == 0);
    }

    /* no QOS_MONITORING event in the notification: the reports are not given; and an application session without the callback */
    memset(&seen, 0, sizeof(seen));
    qm_notify(tc, sess, "{\"evSubsUri\":\"http://127.0.0.13:7777/e\",\"evNotifs\":[{\"event\":\"QOS_NOTIF\"}],\"qosMonDatRateReps\":[{\"dlDataRate\":\"1 Mbps\"}]}");
    ABTS_INT_EQUAL(tc, 0, seen.calls);
    _pcf_app_session_add_event_notification(plain, PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING, qm_raw_callback, &seen);
    qm_notify(tc, plain, "{\"evSubsUri\":\"http://127.0.0.13:7777/e\",\"evNotifs\":[{\"event\":\"QOS_MONITORING\"}],\"qosMonDatRateReps\":[{\"dlDataRate\":\"1 Mbps\"}]}");
    ABTS_INT_EQUAL(tc, 0, seen.calls);
    ABTS_INT_EQUAL(tc, 1, seen.raw_calls);
    _pcf_app_session_free(plain);
    _pcf_app_session_free(sess);
}

/*
 * TS 29.514 V19.8.0 clause 4.2.2.23.1 NOTE 1: the subscription of the QoS monitoring of several media components "can only be indicated within the
 * corresponding "medSubComps" entry". The evSubsc of a media subcomponent is made from the request, gets the notification URI of the session, and
 * is in the create and in the update, for the features that the library offers and that the PCF negotiated.
 */
static OpenAPI_list_t *qm_components(abts_case *tc, const pcf_qos_monitoring_request_t *qm, bool rm)
{
    OpenAPI_list_t *list = OpenAPI_list_create(), *subs = OpenAPI_list_create();
    OpenAPI_events_subsc_req_data_t *subsc;
    char what[96];

    subsc = pcf_qos_monitoring_subscription_create(qm, what, sizeof(what));
    ABTS_PTR_NOTNULL(tc, subsc);
    if (rm) {
        OpenAPI_media_component_rm_t *component = ogs_calloc(1, sizeof(*component));
        OpenAPI_media_sub_component_rm_t *sub = ogs_calloc(1, sizeof(*sub));
        cJSON *json = subsc ? OpenAPI_events_subsc_req_data_convertToJSON(subsc) : NULL;

        component->med_comp_n = 3;
        component->f_status = OpenAPI_flow_status_ENABLED;
        sub->f_num = 1;
        sub->ev_subsc = json ? OpenAPI_events_subsc_req_data_rm_parseFromJSON(json) : NULL;
        if (json) cJSON_Delete(json);
        if (subsc) pcf_qos_monitoring_subscription_free(subsc);
        OpenAPI_list_add(subs, OpenAPI_map_create(ogs_strdup("1"), sub));
        component->med_sub_comps = subs;
        OpenAPI_list_add(list, OpenAPI_map_create(ogs_strdup("3"), component));
    } else {
        OpenAPI_media_component_t *component = ogs_calloc(1, sizeof(*component));
        OpenAPI_media_sub_component_t *sub = ogs_calloc(1, sizeof(*sub));

        component->med_comp_n = 3;
        component->f_status = OpenAPI_flow_status_ENABLED;
        sub->f_num = 1;
        sub->ev_subsc = subsc;
        OpenAPI_list_add(subs, OpenAPI_map_create(ogs_strdup("1"), sub));
        component->med_sub_comps = subs;
        OpenAPI_list_add(list, OpenAPI_map_create(ogs_strdup("3"), component));
    }
    return list;
}

static cJSON *qm_sub_ev_subsc(cJSON *container, const char *component)
{
    cJSON *comps = cJSON_GetObjectItemCaseSensitive(container, "medComponents");
    cJSON *comp = comps ? cJSON_GetObjectItemCaseSensitive(comps, component) : NULL;
    cJSON *subs = comp ? cJSON_GetObjectItemCaseSensitive(comp, "medSubComps") : NULL;
    cJSON *sub = subs ? cJSON_GetObjectItemCaseSensitive(subs, "1") : NULL;

    return sub ? cJSON_GetObjectItemCaseSensitive(sub, "evSubsc") : NULL;
}

static void qosmon_sub_component_func(abts_case *tc, void *data)
{
    const uint64_t no61 = PCF_LIB_FEATURES & ~((uint64_t)1 << (61 - 1));
    pcf_qos_monitoring_param_t p[2];
    pcf_qos_monitoring_request_t qm = { p, 2 };
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    pcf_app_session_options_t options;
    OpenAPI_list_t *components;
    ogs_sbi_request_t *request;
    cJSON *json, *req_data, *ev;
    char what[96];

    pcf_qos_monitoring_param_init(&p[0], PCF_QOS_MONITORING_PACKET_DELAY);
    p[0].dl = true;
    p[0].event_detection = true;
    p[0].thresh_dl = 40;
    pcf_qos_monitoring_param_init(&p[1], PCF_QOS_MONITORING_DATA_RATE);
    p[1].ul = true;
    p[1].periodic = true;
    p[1].rep_period = 5;

    /* create */
    components = qm_components(tc, &qm, false);
    memset(&options, 0, sizeof(options));
    request = pcf_policyauthorization_request_create(sess, components, &options);
    json = content_of(tc, request);
    req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
    ev = req_data ? qm_sub_ev_subsc(req_data, "3") : NULL;
    ABTS_PTR_NOTNULL(tc, ev);
    if (ev) {
        cJSON *events = cJSON_GetObjectItemCaseSensitive(ev, "events"), *info = cJSON_GetObjectItemCaseSensitive(ev, "qosMon");
        cJSON *params = cJSON_GetObjectItemCaseSensitive(ev, "reqQosMonParams");

        ABTS_TRUE(tc, cJSON_IsArray(events) && cJSON_GetArraySize(events) == 2);
        ABTS_STR_EQUAL(tc, "http://127.0.0.1:9999/npcf-policyauthorization/v1/app-session-instance/1", string_of(ev, "notifUri") ? string_of(ev, "notifUri") : "");
        ABTS_TRUE(tc, cJSON_IsArray(params) && cJSON_GetArraySize(params) == 2);
        ABTS_TRUE(tc, number_is(info, "repThreshDl", 40));
    }
    /* none at the level of the application session */
    ABTS_TRUE(tc, req_data && cJSON_GetObjectItemCaseSensitive(req_data, "evSubsc") == NULL);
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    ABTS_TRUE(tc, pcf_qos_monitoring_media_components_allowed(components, false, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_qos_monitoring_media_components_allowed(components, false, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, strstr(what, "feature 61") != NULL);
    _pcf_media_components_free(components, false);

    /* update */
    sess->pcf_app_session_id = ogs_strdup("42");
    components = qm_components(tc, &qm, true);
    request = pcf_policyauthorization_request_update(sess, components);
    json = content_of(tc, request);
    req_data = cJSON_GetObjectItemCaseSensitive(json, "ascReqData");
    ev = req_data ? qm_sub_ev_subsc(req_data, "3") : NULL;
    ABTS_PTR_NOTNULL(tc, ev);
    if (ev) {
        ABTS_STR_EQUAL(tc, "http://127.0.0.1:9999/npcf-policyauthorization/v1/app-session-instance/1", string_of(ev, "notifUri") ? string_of(ev, "notifUri") : "");
        ABTS_TRUE(tc, cJSON_GetObjectItemCaseSensitive(ev, "qosMonDatRate") == NULL);
    }
    if (json) cJSON_Delete(json);
    if (request) ogs_sbi_request_free(request);
    ABTS_TRUE(tc, pcf_qos_monitoring_media_components_allowed(components, true, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    ABTS_TRUE(tc, !pcf_qos_monitoring_media_components_allowed(components, true, no61, PCF_LIB_FEATURES_HI, what, sizeof(what)));
    _pcf_media_components_free(components, true);

    /* only the events that the table allows in the evSubsc of a media subcomponent */
    {
        OpenAPI_list_t *list = qm_components(tc, &qm, false);
        OpenAPI_map_t *map = list->first->data;
        OpenAPI_media_component_t *component = map->value;
        OpenAPI_media_sub_component_t *sub = ((OpenAPI_map_t *)component->med_sub_comps->first->data)->value;
        OpenAPI_af_event_subscription_t *event = ogs_calloc(1, sizeof(*event));

        event->event = OpenAPI_npcf_af_event_USAGE_REPORT;
        OpenAPI_list_add(sub->ev_subsc->events, event);
        ABTS_TRUE(tc, !pcf_qos_monitoring_media_components_allowed(list, false, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what)));
        ABTS_TRUE(tc, strstr(what, "USAGE_REPORT") != NULL);
        _pcf_media_components_free(list, false);
    }

    /* an invalid request gives no subscription */
    p[1].type = p[0].type;
    ABTS_TRUE(tc, pcf_qos_monitoring_subscription_create(&qm, what, sizeof(what)) == NULL);
    _pcf_app_session_free(sess);
}


/*
 * ---- The BDT warning notification: TS 29.554 clauses 4.2.2.2, 4.2.3.2, 4.2.3.3, 4.2.4.2, 5.5.2, 5.6.2.3, 5.6.2.10 and 5.8 ----
 *
 * The PCF of the test is a server on the loopback interface that records the request that it gets and answers with what the test has
 * set; the notification endpoint of the library is the first SBI server of the application, which is another one. The PCF sends its
 * notification with a client, as a PCF does.
 */
typedef struct pcf_double_s {
    ogs_sbi_server_t *server;
    unsigned int port;
    int requests;                   /* the requests that it got */
    char method[16];
    char uri[256];
    char content_type[80];
    char content[2048];
    int answer_status;              /* the answer to the next request */
    char location[160];             /* the Location header of the answer, if answer_location is set */
    const char *answer_location;
    const char *answer_body;
} pcf_double_t;

typedef struct bdt_warn_s {
    int calls;                      /* the results of the operations */
    pcf_bdt_policy_t *policy;
    pcf_bdt_operation_t operation;
    bool success;
    int http_status;
    int notifications;              /* the BDT warning notifications */
    char ref_id[64];
    char window_start[40];
    char window_stop[40];
    int num_candidates;
    int candidate_id[4];
    char candidate_start[4][40];
    char candidate_max_dl[4][40];
    int select_in_callback;         /* -1: nothing; else the transfer policy that the callback selects (0: none is acceptable) */
    bool select_returned;
} bdt_warn_t;

/* The answer to a Create names the new Individual BDT policy resource on the PCF of the test */
static void location_for(pcf_double_t *d, const char *id)
{
    snprintf(d->location, sizeof(d->location), "http://127.0.0.1:%u/npcf-bdtpolicycontrol/v1/bdtpolicies/%s", d->port, id);
    d->answer_location = d->location;
}

static ogs_sbi_server_t *start_loopback_server(unsigned int *port)
{
    ogs_sockaddr_t *address = NULL;
    ogs_sbi_server_t *server;
    socklen_t length;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_INET, "127.0.0.1", 0, AI_PASSIVE));
    ogs_sbi_self()->tls.server.scheme = OpenAPI_uri_scheme_http;
    server = ogs_sbi_server_add(NULL, OpenAPI_uri_scheme_http, address, NULL);
    ogs_freeaddrinfo(address);
    ogs_assert(server);
    server->actions->start(server, ogs_sbi_server_handler);
    length = sizeof(struct sockaddr_storage);
    getsockname(server->node.sock->fd, &server->node.addr->sa, &length);
    *port = OGS_PORT(server->node.addr);
    return server;
}

static void double_answer(pcf_double_t *d, ogs_event_t *e)
{
    ogs_sbi_request_t *request = e->sbi.request;
    ogs_sbi_stream_t *stream = ogs_sbi_stream_find_by_id(OGS_POINTER_TO_UINT(e->sbi.data));
    ogs_sbi_response_t *response;
    const char *type;

    ogs_assert(request && stream);
    d->requests++;
    ogs_cpystrn(d->method, request->h.method ? request->h.method : "", sizeof(d->method));
    ogs_cpystrn(d->uri, request->h.uri ? request->h.uri : "", sizeof(d->uri));
    /* the HTTP/2 server keeps the field names as they were received, in lower case */
    type = ogs_sbi_header_get(request->http.headers, "content-type");
    if (!type)
        type = ogs_sbi_header_get(request->http.headers, OGS_SBI_CONTENT_TYPE);
    ogs_cpystrn(d->content_type, type ? type : "", sizeof(d->content_type));
    ogs_cpystrn(d->content, request->http.content ? request->http.content : "", sizeof(d->content));
    response = ogs_sbi_response_new();
    ogs_assert(response);
    response->status = d->answer_status;
    if (d->answer_location) ogs_sbi_header_set(response->http.headers, OGS_SBI_LOCATION, d->answer_location);
    if (d->answer_body) {
        response->http.content = ogs_strdup(d->answer_body);
        response->http.content_length = strlen(d->answer_body);
        ogs_sbi_header_set(response->http.headers, OGS_SBI_CONTENT_TYPE, OGS_SBI_CONTENT_JSON_TYPE);
    }
    ogs_assert(true == ogs_sbi_server_send_response(stream, response));
}

/* The event loop of an NF, with the PCF of the test answering its requests, until done() says so or the time is up */
typedef bool (*done_f)(void *context);

static void pump(pcf_double_t *d, done_f done, void *context)
{
    ogs_time_t end = ogs_time_now() + ogs_time_from_msec(5000);

    while (!done(context) && ogs_time_now() < end) {
        ogs_event_t *e = NULL;

        ogs_pollset_poll(ogs_app()->pollset, ogs_time_from_msec(50));
        ogs_timer_mgr_expire(ogs_app()->timer_mgr);
        while (OGS_OK == ogs_queue_trypop(ogs_app()->queue, (void **)&e)) {
            if (!pcf_session_process_event(e) && e->id == OGS_EVENT_SBI_SERVER)
                double_answer(d, e);
            ogs_event_free(e);
        }
    }
}

typedef struct want_s {
    const bdt_warn_t *w;
    int calls;
} want_t;

static bool result_arrived(void *context)
{
    const want_t *want = context;

    return want->w->calls >= want->calls;
}

static void bdt_result_cb(pcf_bdt_policy_t *policy, const pcf_bdt_result_t *result, void *user_data)
{
    bdt_warn_t *w = user_data;

    w->calls++;
    w->policy = policy;
    w->operation = result->operation;
    w->success = result->success;
    w->http_status = result->http_status;
}

static void bdt_warning_cb(pcf_bdt_policy_t *policy, const pcf_bdt_notification_t *n, void *user_data)
{
    bdt_warn_t *w = user_data;
    int i;

    w->notifications++;
    w->policy = policy;
    ogs_cpystrn(w->ref_id, n->bdt_ref_id, sizeof(w->ref_id));
    ogs_cpystrn(w->window_start, n->window_start ? n->window_start : "", sizeof(w->window_start));
    ogs_cpystrn(w->window_stop, n->window_stop ? n->window_stop : "", sizeof(w->window_stop));
    w->num_candidates = n->num_candidates;
    for (i = 0; i < n->num_candidates && i < 4; i++) {
        w->candidate_id[i] = n->candidates[i].trans_policy_id;
        ogs_cpystrn(w->candidate_start[i], n->candidates[i].start_time, sizeof(w->candidate_start[i]));
        ogs_cpystrn(w->candidate_max_dl[i], n->candidates[i].max_bit_rate_dl ? n->candidates[i].max_bit_rate_dl : "", sizeof(w->candidate_max_dl[i]));
    }
    w->select_returned = false;
    if (w->select_in_callback >= 0)
        w->select_returned = pcf_bdt_policy_select(policy, w->select_in_callback);
}

/* The operation that was started waits for the answer of the PCF of the test: until its result callback has been called */
static void wait_for_result(abts_case *tc, pcf_double_t *d, bdt_warn_t *w, int calls)
{
    want_t want;

    want.w = w;
    want.calls = calls;
    pump(d, result_arrived, &want);
    ABTS_INT_EQUAL(tc, calls, w->calls);
}

typedef struct post_s {
    bool done;
    int status;
} post_t;

static int post_callback(int status, ogs_sbi_response_t *response, void *data)
{
    post_t *p = data;

    p->done = true;
    p->status = (status == OGS_OK && response) ? response->status : -1;
    if (response) ogs_sbi_response_free(response);
    return OGS_OK;
}

static bool post_done(void *context)
{
    return ((post_t *)context)->done;
}

/* The PCF sends a request to the notification URI; the status that the consumer answers */
static int notify_from_pcf(abts_case *tc, pcf_double_t *d, ogs_sbi_client_t *client, const char *uri, const char *method, const char *content)
{
    post_t p;
    ogs_sbi_request_t *request = ogs_sbi_request_new();

    memset(&p, 0, sizeof(p));
    request->h.method = ogs_strdup(method);
    request->h.uri = ogs_strdup(uri);
    request->h.api.version = ogs_strdup("v1");
    if (content) {
        request->http.content = ogs_strdup(content);
        request->http.content_length = strlen(content);
        ogs_sbi_header_set(request->http.headers, OGS_SBI_CONTENT_TYPE, OGS_SBI_CONTENT_JSON_TYPE);
    }
    ABTS_TRUE(tc, ogs_sbi_client_send_request(client, post_callback, request, &p));
    ogs_sbi_request_free(request);
    pump(d, post_done, &p);
    ABTS_TRUE(tc, p.done);
    return p.status;
}

#define BDT_WINDOW_1 "\"recTimeInt\":{\"startTime\":\"2030-03-05T01:00:00Z\",\"stopTime\":\"2030-03-05T05:00:00Z\"}"
#define BDT_ANSWER(features, req) "{\"bdtPolData\":{\"bdtRefId\":\"ref-9\",\"transfPolicies\":[{\"transPolicyId\":1,\"ratingGroup\":10," BDT_WINDOW_1 "}]," \
    "\"suppFeat\":\"" features "\"},\"bdtReqData\":{\"aspId\":\"asp\",\"desTimeInt\":{\"startTime\":\"2030-03-05T00:00:00Z\",\"stopTime\":\"2030-03-05T12:00:00Z\"}," \
    "\"numOfUes\":5,\"volPerUe\":{\"totalVolume\":1000}" req "}}"
#define BDT_CANDIDATES "\"candPolicies\":[{\"transPolicyId\":2,\"ratingGroup\":10,\"recTimeInt\":{\"startTime\":\"2030-03-05T05:00:00Z\",\"stopTime\":\"2030-03-05T09:00:00Z\"}," \
    "\"maxBitRateDl\":\"5 Mbps\"},{\"transPolicyId\":3,\"ratingGroup\":10,\"recTimeInt\":{\"startTime\":\"2030-03-06T01:00:00Z\",\"stopTime\":\"2030-03-06T05:00:00Z\"}}]"
#define BDT_NOTIFICATION "{\"bdtRefId\":\"ref-9\",\"timeWindow\":{\"startTime\":\"2030-03-05T02:00:00Z\",\"stopTime\":\"2030-03-05T03:00:00Z\"}," BDT_CANDIDATES "}"

/* The body of the request that the PCF of the test got, as JSON */
static cJSON *double_body(abts_case *tc, const pcf_double_t *d)
{
    cJSON *json = cJSON_Parse(d->content);

    ABTS_PTR_NOTNULL(tc, json);
    return json;
}

static void bdt_warning_notification_f39381517850_func(abts_case *tc, void *data)
{
    pcf_double_t pcf;
    ogs_sbi_server_t *app_server;
    unsigned int app_port = 0;
    ogs_sockaddr_t *address = NULL;
    ogs_sbi_client_t *client;
    pcf_session_t *pcf_session;
    pcf_bdt_request_t request;
    pcf_bdt_policy_t *policy;
    pcf_bdt_transfer_policy_t t;
    bdt_warn_t w, w2, w3;
    cJSON *json, *patch;
    char notif_uri[256];
    const char *text;
    int calls = 0;

    memset(&pcf, 0, sizeof(pcf));
    memset(&w, 0, sizeof(w));
    w.select_in_callback = -1;
    app_server = start_loopback_server(&app_port);
    pcf.server = start_loopback_server(&pcf.port);
    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_INET, "127.0.0.1", pcf.port, 0));
    pcf_session = pcf_session_new(address);
    ogs_freeaddrinfo(address);
    ABTS_PTR_NOTNULL(tc, pcf_session);
    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_INET, "127.0.0.1", app_port, 0));
    client = ogs_sbi_client_add(OpenAPI_uri_scheme_http, NULL, 0, address, NULL);
    ogs_freeaddrinfo(address);
    ABTS_PTR_NOTNULL(tc, client);
    if (!pcf_session || !client) return;

    memset(&request, 0, sizeof(request));
    request.asp_id = "asp";
    request.start_time = "2030-03-05T00:00:00Z";
    request.stop_time = "2030-03-05T12:00:00Z";
    request.num_of_ues = 5;
    request.total_volume = 1000;
    request.downlink_volume = request.uplink_volume = request.duration = -1;

    /* clause 4.2.2.2: the Create asks for the BDT warning notification with warnNotifReq and the notification URI; clause 5.8: it offers the features */
    request.warning_callback = bdt_warning_cb;
    pcf.answer_status = 201;
    location_for(&pcf, "p1");
    pcf.answer_body = BDT_ANSWER("15", ",\"warnNotifReq\":true");
    ABTS_TRUE(tc, pcf_session_create_bdt_policy(pcf_session, &request, bdt_result_cb, &w));
    wait_for_result(tc, &pcf, &w, ++calls);
    ABTS_INT_EQUAL(tc, 1, pcf.requests);
    ABTS_STR_EQUAL(tc, "POST", pcf.method);
    ABTS_PTR_NOTNULL(tc, strstr(pcf.uri, "/npcf-bdtpolicycontrol/v1/bdtpolicies"));
    notif_uri[0] = 0;
    json = double_body(tc, &pcf);
    if (json) {
        /* the features: BdtNotification_5G (1), PatchCorrection (3) and BdtNotifUriPatch (5) */
        ABTS_STR_EQUAL(tc, "15", string_of(json, "suppFeat") ? string_of(json, "suppFeat") : "(none)");
        ABTS_TRUE(tc, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(json, "warnNotifReq")));
        text = string_of(json, "notifUri");
        ABTS_PTR_NOTNULL(tc, text);
        if (text) {
            ogs_cpystrn(notif_uri, text, sizeof(notif_uri));
            ABTS_TRUE(tc, !strncmp(text, "http://127.0.0.1:", 17));
            ABTS_PTR_NOTNULL(tc, strstr(text, "/npcf-bdtpolicycontrol/v1/bdt-notification"));
            ABTS_INT_EQUAL(tc, (int)app_port, atoi(text + 17));
        }
        cJSON_Delete(json);
    }
    ABTS_TRUE(tc, w.success);
    ABTS_INT_EQUAL(tc, PCF_BDT_OP_CREATE, w.operation);
    policy = w.policy;
    ABTS_PTR_NOTNULL(tc, policy);
    ABTS_TRUE(tc, policy && pcf_bdt_policy_warnings_enabled(policy));
    if (!notif_uri[0] || !policy) goto end;

    /* clause 4.2.4.2: the PCF sends the Notification to the notification URI: the consumer acknowledges it with 204 and the callback gets it, with the candidates */
    ABTS_INT_EQUAL(tc, 204, notify_from_pcf(tc, &pcf, client, notif_uri, "POST", BDT_NOTIFICATION));
    ABTS_INT_EQUAL(tc, 1, w.notifications);
    ABTS_STR_EQUAL(tc, "ref-9", w.ref_id);
    ABTS_STR_EQUAL(tc, "2030-03-05T02:00:00Z", w.window_start);
    ABTS_STR_EQUAL(tc, "2030-03-05T03:00:00Z", w.window_stop);
    ABTS_INT_EQUAL(tc, 2, w.num_candidates);
    ABTS_INT_EQUAL(tc, 2, w.candidate_id[0]);
    ABTS_STR_EQUAL(tc, "2030-03-05T05:00:00Z", w.candidate_start[0]);
    ABTS_STR_EQUAL(tc, "5 Mbps", w.candidate_max_dl[0]);
    ABTS_INT_EQUAL(tc, 3, w.candidate_id[1]);

    /* a request that is not accepted gets an error response (clause 4.2.4.2): a body that is not valid, no bdtRefId, a candidate without its window, a BDT policy that is not known, another method */
    ABTS_INT_EQUAL(tc, 400, notify_from_pcf(tc, &pcf, client, notif_uri, "POST", "not json"));
    ABTS_INT_EQUAL(tc, 400, notify_from_pcf(tc, &pcf, client, notif_uri, "POST", "{\"candPolicies\":[]}"));
    ABTS_INT_EQUAL(tc, 400, notify_from_pcf(tc, &pcf, client, notif_uri, "POST",
                "{\"bdtRefId\":\"ref-9\",\"candPolicies\":[{\"transPolicyId\":2,\"ratingGroup\":10}]}"));
    ABTS_INT_EQUAL(tc, 404, notify_from_pcf(tc, &pcf, client, notif_uri, "POST", "{\"bdtRefId\":\"ref-unknown\"}"));
    ABTS_INT_EQUAL(tc, 405, notify_from_pcf(tc, &pcf, client, notif_uri, "GET", NULL));
    ABTS_INT_EQUAL(tc, 1, w.notifications);

    /* clause 4.2.3.2: the candidate that the callback selects goes to the PCF in a PatchBdtPolicy with its selTransPolicyId, and the candidates replace the offered policies */
    w.select_in_callback = 3;
    pcf.answer_status = 204;
    pcf.answer_location = NULL;
    pcf.answer_body = NULL;
    pcf.requests = 0;
    ABTS_INT_EQUAL(tc, 204, notify_from_pcf(tc, &pcf, client, notif_uri, "POST", BDT_NOTIFICATION));
    ABTS_TRUE(tc, w.select_returned);
    wait_for_result(tc, &pcf, &w, ++calls);
    ABTS_INT_EQUAL(tc, 1, pcf.requests);
    ABTS_STR_EQUAL(tc, "PATCH", pcf.method);
    ABTS_PTR_NOTNULL(tc, strstr(pcf.uri, "/npcf-bdtpolicycontrol/v1/bdtpolicies/p1"));
    ABTS_PTR_NOTNULL(tc, strstr(pcf.content_type, "application/merge-patch+json"));
    json = double_body(tc, &pcf);
    if (json) {
        patch = cJSON_GetObjectItemCaseSensitive(json, "bdtPolData");
        ABTS_PTR_NOTNULL(tc, patch);
        ABTS_INT_EQUAL(tc, 3, cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(patch, "selTransPolicyId")) ?
                cJSON_GetObjectItemCaseSensitive(patch, "selTransPolicyId")->valueint : -1);
        ABTS_PTR_EQUAL(tc, NULL, cJSON_GetObjectItemCaseSensitive(json, "bdtReqData"));
        cJSON_Delete(json);
    }
    ABTS_INT_EQUAL(tc, PCF_BDT_OP_SELECT, w.operation);
    ABTS_TRUE(tc, w.success);
    ABTS_INT_EQUAL(tc, 3, pcf_bdt_policy_get_selected_transfer_policy_id(policy));
    ABTS_INT_EQUAL(tc, 2, pcf_bdt_policy_get_num_transfer_policies(policy));
    ABTS_TRUE(tc, pcf_bdt_policy_get_transfer_policy(policy, 1, &t));
    ABTS_INT_EQUAL(tc, 3, t.trans_policy_id);
    ABTS_STR_EQUAL(tc, "2030-03-06T01:00:00Z", t.start_time);

    /* clause 4.2.3.2: with BdtNotification_5G the value 0 says that none of the candidates is selected; it is for the re-negotiation, so it is not sent without a notification */
    ABTS_TRUE(tc, !pcf_bdt_policy_select(policy, 0));
    ABTS_INT_EQUAL(tc, 1, pcf.requests);
    w.select_in_callback = 0;
    pcf.requests = 0;
    ABTS_INT_EQUAL(tc, 204, notify_from_pcf(tc, &pcf, client, notif_uri, "POST", BDT_NOTIFICATION));
    ABTS_TRUE(tc, w.select_returned);
    wait_for_result(tc, &pcf, &w, ++calls);
    ABTS_INT_EQUAL(tc, 1, pcf.requests);
    ABTS_STR_EQUAL(tc, "PATCH", pcf.method);
    json = double_body(tc, &pcf);
    if (json) {
        patch = cJSON_GetObjectItemCaseSensitive(json, "bdtPolData");
        ABTS_PTR_NOTNULL(tc, patch);
        ABTS_TRUE(tc, cJSON_IsNumber(cJSON_GetObjectItemCaseSensitive(patch, "selTransPolicyId")));
        ABTS_INT_EQUAL(tc, 0, cJSON_GetObjectItemCaseSensitive(patch, "selTransPolicyId") ?
                cJSON_GetObjectItemCaseSensitive(patch, "selTransPolicyId")->valueint : -1);
        cJSON_Delete(json);
    }
    ABTS_TRUE(tc, w.success);
    ABTS_INT_EQUAL(tc, 0, pcf_bdt_policy_get_selected_transfer_policy_id(policy));
    /* a transfer policy that is neither offered nor a candidate is not selected */
    ABTS_TRUE(tc, !pcf_bdt_policy_select(policy, 7));
    ABTS_TRUE(tc, !pcf_bdt_policy_select(policy, 0));

    /* clause 4.2.3.3: the Stop of the warning notifications is a PatchBdtPolicy with warnNotifReq false in bdtReqData; later notifications are not for the consumer */
    pcf.requests = 0;
    ABTS_INT_EQUAL(tc, 1, pcf_bdt_policy_warning_notifications(policy, false, NULL));
    wait_for_result(tc, &pcf, &w, ++calls);
    ABTS_INT_EQUAL(tc, 1, pcf.requests);
    ABTS_STR_EQUAL(tc, "PATCH", pcf.method);
    json = double_body(tc, &pcf);
    if (json) {
        patch = cJSON_GetObjectItemCaseSensitive(json, "bdtReqData");
        ABTS_PTR_NOTNULL(tc, patch);
        ABTS_TRUE(tc, cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(patch, "warnNotifReq")));
        ABTS_PTR_EQUAL(tc, NULL, cJSON_GetObjectItemCaseSensitive(patch, "notifUri"));
        ABTS_PTR_EQUAL(tc, NULL, cJSON_GetObjectItemCaseSensitive(json, "bdtPolData"));
        cJSON_Delete(json);
    }
    ABTS_INT_EQUAL(tc, PCF_BDT_OP_WARNING, w.operation);
    ABTS_TRUE(tc, w.success);
    ABTS_TRUE(tc, !pcf_bdt_policy_warnings_enabled(policy));
    ABTS_INT_EQUAL(tc, 0, pcf_bdt_policy_warning_notifications(policy, false, NULL));
    ABTS_INT_EQUAL(tc, 404, notify_from_pcf(tc, &pcf, client, notif_uri, "POST", BDT_NOTIFICATION));
    /* and the consumer asks again: warnNotifReq true, with the notification URI because BdtNotifUriPatch was negotiated */
    pcf.requests = 0;
    ABTS_INT_EQUAL(tc, 1, pcf_bdt_policy_warning_notifications(policy, true, bdt_warning_cb));
    wait_for_result(tc, &pcf, &w, ++calls);
    json = double_body(tc, &pcf);
    if (json) {
        patch = cJSON_GetObjectItemCaseSensitive(json, "bdtReqData");
        ABTS_TRUE(tc, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(patch, "warnNotifReq")));
        ABTS_STR_EQUAL(tc, notif_uri, string_of(patch, "notifUri") ? string_of(patch, "notifUri") : "(none)");
        cJSON_Delete(json);
    }
    ABTS_TRUE(tc, pcf_bdt_policy_warnings_enabled(policy));

    /* without the callback and with a PCF that does not support BdtNotification_5G (clause 5.8) there is no warning notification: the Create does not ask for it, or the feature is not there */
    memset(&w2, 0, sizeof(w2));
    w2.select_in_callback = -1;
    request.warning_callback = NULL;
    pcf.answer_status = 201;
    location_for(&pcf, "p2");
    pcf.answer_body = BDT_ANSWER("4", "");
    pcf.requests = 0;
    ABTS_TRUE(tc, pcf_session_create_bdt_policy(pcf_session, &request, bdt_result_cb, &w2));
    wait_for_result(tc, &pcf, &w2, 1);
    json = double_body(tc, &pcf);
    if (json) {
        ABTS_STR_EQUAL(tc, "15", string_of(json, "suppFeat") ? string_of(json, "suppFeat") : "(none)");
        ABTS_PTR_EQUAL(tc, NULL, cJSON_GetObjectItemCaseSensitive(json, "warnNotifReq"));
        ABTS_PTR_EQUAL(tc, NULL, cJSON_GetObjectItemCaseSensitive(json, "notifUri"));
        cJSON_Delete(json);
    }
    ABTS_TRUE(tc, w2.success && w2.policy && !pcf_bdt_policy_warnings_enabled(w2.policy));
    /* the PCF does not support the notification: it cannot be asked for, and none is selected */
    ABTS_INT_EQUAL(tc, -1, pcf_bdt_policy_warning_notifications(w2.policy, true, bdt_warning_cb));
    ABTS_TRUE(tc, !pcf_bdt_policy_select(w2.policy, 0));

    /* a policy that was asked for with the callback and that the PCF answers without the feature is not enabled */
    memset(&w3, 0, sizeof(w3));
    w3.select_in_callback = -1;
    request.warning_callback = bdt_warning_cb;
    location_for(&pcf, "p3");
    pcf.answer_body = BDT_ANSWER("4", "");
    ABTS_TRUE(tc, pcf_session_create_bdt_policy(pcf_session, &request, bdt_result_cb, &w3));
    wait_for_result(tc, &pcf, &w3, 1);
    ABTS_TRUE(tc, w3.success && w3.policy && !pcf_bdt_policy_warnings_enabled(w3.policy));

    /* a policy that the consumer read, and did not create: clause 4.2.3.3 needs BdtNotifUriPatch to set the notification URI, and the features of the resource are those that the answer names */
    memset(&w3, 0, sizeof(w3));
    w3.select_in_callback = -1;
    pcf.answer_status = 200;
    pcf.answer_location = NULL;
    pcf.answer_body = BDT_ANSWER("15", ",\"warnNotifReq\":false");
    ABTS_TRUE(tc, pcf_session_get_bdt_policy(pcf_session, "p4", bdt_result_cb, &w3));
    wait_for_result(tc, &pcf, &w3, 1);
    ABTS_TRUE(tc, w3.success && w3.policy);
    pcf.answer_status = 204;
    pcf.answer_body = NULL;
    pcf.requests = 0;
    if (w3.policy) {
        ABTS_INT_EQUAL(tc, 1, pcf_bdt_policy_warning_notifications(w3.policy, true, bdt_warning_cb));
        wait_for_result(tc, &pcf, &w3, 2);
        ABTS_STR_EQUAL(tc, "PATCH", pcf.method);
        ABTS_PTR_NOTNULL(tc, strstr(pcf.uri, "/bdtpolicies/p4"));
        json = double_body(tc, &pcf);
        if (json) {
            patch = cJSON_GetObjectItemCaseSensitive(json, "bdtReqData");
            ABTS_TRUE(tc, cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(patch, "warnNotifReq")));
            ABTS_STR_EQUAL(tc, notif_uri, string_of(patch, "notifUri") ? string_of(patch, "notifUri") : "(none)");
            cJSON_Delete(json);
        }
        ABTS_TRUE(tc, pcf_bdt_policy_warnings_enabled(w3.policy));
    }
    /* the same policy, already asking for the notification at this consumer's URI: nothing is sent */
    memset(&w3, 0, sizeof(w3));
    w3.select_in_callback = -1;
    pcf.answer_status = 200;
    {
        char answer[1024];

        snprintf(answer, sizeof(answer), BDT_ANSWER("15", ",\"warnNotifReq\":true,\"notifUri\":\"%s\""), notif_uri);
        pcf.answer_body = answer;
        ABTS_TRUE(tc, pcf_session_get_bdt_policy(pcf_session, "p5", bdt_result_cb, &w3));
        wait_for_result(tc, &pcf, &w3, 1);
        pcf.requests = 0;
        if (w3.policy) {
            ABTS_INT_EQUAL(tc, 0, pcf_bdt_policy_warning_notifications(w3.policy, true, bdt_warning_cb));
            ABTS_INT_EQUAL(tc, 0, pcf.requests);
            ABTS_TRUE(tc, pcf_bdt_policy_warnings_enabled(w3.policy));
        }
    }
    /* the PCF answers a read without the feature BdtNotifUriPatch: the notification URI cannot be set on a policy that was not created here */
    memset(&w3, 0, sizeof(w3));
    w3.select_in_callback = -1;
    pcf.answer_body = BDT_ANSWER("5", ",\"warnNotifReq\":false");
    ABTS_TRUE(tc, pcf_session_get_bdt_policy(pcf_session, "p6", bdt_result_cb, &w3));
    wait_for_result(tc, &pcf, &w3, 1);
    pcf.requests = 0;
    if (w3.policy) {
        ABTS_INT_EQUAL(tc, -1, pcf_bdt_policy_warning_notifications(w3.policy, true, bdt_warning_cb));
        ABTS_INT_EQUAL(tc, 0, pcf.requests);
    }
    /* a read policy whose notification goes to another consumer: its notification URI is not taken over, and its notification is not stopped */
    memset(&w3, 0, sizeof(w3));
    w3.select_in_callback = -1;
    pcf.answer_body = BDT_ANSWER("15", ",\"warnNotifReq\":true,\"notifUri\":\"http://192.0.2.7:7777/other\"");
    ABTS_TRUE(tc, pcf_session_get_bdt_policy(pcf_session, "p7", bdt_result_cb, &w3));
    wait_for_result(tc, &pcf, &w3, 1);
    pcf.requests = 0;
    if (w3.policy) {
        ABTS_INT_EQUAL(tc, -1, pcf_bdt_policy_warning_notifications(w3.policy, true, bdt_warning_cb));
        ABTS_INT_EQUAL(tc, -1, pcf_bdt_policy_warning_notifications(w3.policy, false, NULL));
        ABTS_INT_EQUAL(tc, 0, pcf.requests);
        ABTS_TRUE(tc, !pcf_bdt_policy_warnings_enabled(w3.policy));
    }
    (void)calls;

end:
    ogs_sbi_client_remove(client);
    pcf_session_free(pcf_session);
    ogs_sbi_server_remove(pcf.server);
    ogs_sbi_server_remove(app_server);
}

/*
 * The Create and the Get that the Media AF has the PCF consumer library send for a Background Data Transfer policy (TS 26.510 clauses 5.5.2 and
 * 5.5.3.2). The PCF of the test records the request that it got and the body is read back. The fields of the request are given here; how the
 * Media AF takes them from the schedule of a policy template (the numberOfUes, the estimatedDataVolumePerUe, the start time and the duration of
 * a window) is in src/mediaaf/bdt-schedule.c of rt-5gms-application-function.
 */
static pcf_session_t *bdt_pcf_start(abts_case *tc, pcf_double_t *pcf)
{
    ogs_sockaddr_t *address = NULL;
    pcf_session_t *pcf_session;

    memset(pcf, 0, sizeof(*pcf));
    pcf->server = start_loopback_server(&pcf->port);
    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_INET, "127.0.0.1", pcf->port, 0));
    pcf_session = pcf_session_new(address);
    ogs_freeaddrinfo(address);
    ABTS_PTR_NOTNULL(tc, pcf_session);
    return pcf_session;
}

static void bdt_pcf_stop(pcf_double_t *pcf, pcf_session_t *pcf_session)
{
    pcf_session_free(pcf_session);
    /* stopped before it is removed: the socket and its place in the poll set are given back */
    pcf->server->actions->stop(pcf->server);
    ogs_sbi_server_remove(pcf->server);
}

/* A request for a policy: a window of twelve hours, five UEs and a total volume; the volumes and the duration that are not given are negative */
static void bdt_request_init(pcf_bdt_request_t *request)
{
    memset(request, 0, sizeof(*request));
    request->asp_id = "asp";
    request->start_time = "2030-03-05T00:00:00Z";
    request->stop_time = "2030-03-05T12:00:00Z";
    request->num_of_ues = 5;
    request->total_volume = 1000;
    request->downlink_volume = request->uplink_volume = request->duration = -1;
}

/* The Create of the request, answered by the PCF of the test: the body that the PCF got, as JSON (NULL if there is none) */
static cJSON *bdt_create_sent(abts_case *tc, pcf_session_t *pcf_session, pcf_double_t *pcf, const pcf_bdt_request_t *request)
{
    bdt_warn_t w;
    int before = pcf->requests;

    memset(&w, 0, sizeof(w));
    w.select_in_callback = -1;
    pcf->answer_status = 201;
    location_for(pcf, "p1");
    pcf->answer_body = BDT_ANSWER("15", "");
    ABTS_TRUE(tc, pcf_session_create_bdt_policy(pcf_session, request, bdt_result_cb, &w));
    wait_for_result(tc, pcf, &w, 1);
    ABTS_INT_EQUAL(tc, before + 1, pcf->requests);
    ABTS_STR_EQUAL(tc, "POST", pcf->method);
    ABTS_PTR_NOTNULL(tc, strstr(pcf->uri, "/npcf-bdtpolicycontrol/v1/bdtpolicies"));
    ABTS_TRUE(tc, w.success);
    if (w.policy) pcf_bdt_policy_release(w.policy);
    return before + 1 == pcf->requests ? double_body(tc, pcf) : NULL;
}

/* The attribute is a number that is exactly this value (the volumes and the duration are whole numbers) */
static bool bdt_number_is(const cJSON *object, const char *name, double want)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive((cJSON *)object, name);

    return cJSON_IsNumber(item) && item->valuedouble == want;
}

static bool bdt_ends_with(const char *text, const char *suffix)
{
    size_t n = strlen(text), m = strlen(suffix);

    return n >= m && !strcmp(text + n - m, suffix);
}

static bool bdt_member_absent(const cJSON *object, const char *name)
{
    return cJSON_GetObjectItemCaseSensitive((cJSON *)object, name) == NULL;
}

/*
 * TS 26.510 clause 5.5.3.2: the policy that a template names with its bdtPolicyId is retrieved with the Npcf_BDTPolicyControl operation of
 * clause 5.3.3.3.1 of TS 29.554, which is a GET on the Individual BDT policy resource: no body, no query parameter, and the BdtPolicy of the 200
 * answer is read; a 404 is a failure of the operation.
 */
static void test_24861a204986_the_get_of_a_bdt_policy_is_a_get_on_the_individual_policy_resource_without_a_body(abts_case *tc, void *data)
{
    pcf_double_t pcf;
    pcf_session_t *pcf_session = bdt_pcf_start(tc, &pcf);
    bdt_warn_t w;

    if (!pcf_session) return;
    memset(&w, 0, sizeof(w));
    w.select_in_callback = -1;
    pcf.answer_status = 200;
    pcf.answer_body = BDT_ANSWER("15", "");
    ABTS_TRUE(tc, pcf_session_get_bdt_policy(pcf_session, "p7", bdt_result_cb, &w));
    wait_for_result(tc, &pcf, &w, 1);
    ABTS_INT_EQUAL(tc, 1, pcf.requests);
    ABTS_STR_EQUAL(tc, "GET", pcf.method);
    ABTS_PTR_NOTNULL(tc, strstr(pcf.uri, "/npcf-bdtpolicycontrol/v1/bdtpolicies/p7"));
    ABTS_TRUE(tc, bdt_ends_with(pcf.uri, "/bdtpolicies/p7"));
    ABTS_TRUE(tc, strchr(pcf.uri, '?') == NULL);
    ABTS_STR_EQUAL(tc, "", pcf.content);
    ABTS_TRUE(tc, w.success);
    ABTS_INT_EQUAL(tc, PCF_BDT_OP_GET, w.operation);
    ABTS_INT_EQUAL(tc, 200, w.http_status);
    ABTS_PTR_NOTNULL(tc, w.policy);
    if (w.policy) {
        /* the BdtPolicy of the answer is the one that the consumer has */
        ABTS_STR_EQUAL(tc, "ref-9", pcf_bdt_policy_get_ref_id(w.policy) ? pcf_bdt_policy_get_ref_id(w.policy) : "(none)");
        ABTS_INT_EQUAL(tc, 1, pcf_bdt_policy_get_num_transfer_policies(w.policy));
        pcf_bdt_policy_release(w.policy);
    }

    /* an Individual BDT policy that the PCF does not have: the failure is the answer of the PCF */
    memset(&w, 0, sizeof(w));
    w.select_in_callback = -1;
    pcf.requests = 0;
    pcf.answer_status = 404;
    pcf.answer_body = "{\"title\":\"Not Found\",\"status\":404}";
    ABTS_TRUE(tc, pcf_session_get_bdt_policy(pcf_session, "p8", bdt_result_cb, &w));
    wait_for_result(tc, &pcf, &w, 1);
    ABTS_INT_EQUAL(tc, 1, pcf.requests);
    ABTS_STR_EQUAL(tc, "GET", pcf.method);
    ABTS_TRUE(tc, bdt_ends_with(pcf.uri, "/bdtpolicies/p8"));
    ABTS_TRUE(tc, !w.success);
    ABTS_INT_EQUAL(tc, PCF_BDT_OP_GET, w.operation);
    ABTS_INT_EQUAL(tc, 404, w.http_status);

    bdt_pcf_stop(&pcf, pcf_session);
}

/*
 * TS 26.510 clause 5.5.2: numOfUes of the bdtReqData is populated from the numberOfUes of the window; the Create of the library carries the
 * number of UEs of the request as the integer numOfUes (table 5.6.2.3-1 of TS 29.554). A request without a UE is not sent (implementation choice,
 * the specification is silent: the numberOfUes of a window is at least 1).
 */
static void test_ef65bdfc35ea_numofues_of_the_create_is_the_number_of_ues_of_the_request(abts_case *tc, void *data)
{
    pcf_double_t pcf;
    pcf_session_t *pcf_session = bdt_pcf_start(tc, &pcf);
    pcf_bdt_request_t request;
    bdt_warn_t w;
    cJSON *json;
    int before;

    if (!pcf_session) return;
    bdt_request_init(&request);
    json = bdt_create_sent(tc, pcf_session, &pcf, &request);
    if (json) {
        ABTS_TRUE(tc, bdt_number_is(json, "numOfUes", 5));
        cJSON_Delete(json);
    }
    /* another number: it is not a constant */
    request.num_of_ues = 120000;
    json = bdt_create_sent(tc, pcf_session, &pcf, &request);
    if (json) {
        ABTS_TRUE(tc, bdt_number_is(json, "numOfUes", 120000));
        cJSON_Delete(json);
    }
    request.num_of_ues = 1;
    json = bdt_create_sent(tc, pcf_session, &pcf, &request);
    if (json) {
        ABTS_TRUE(tc, bdt_number_is(json, "numOfUes", 1));
        cJSON_Delete(json);
    }
    /* no UE, or a negative number: nothing is sent to the PCF */
    memset(&w, 0, sizeof(w));
    w.select_in_callback = -1;
    before = pcf.requests;
    request.num_of_ues = 0;
    ABTS_TRUE(tc, !pcf_session_create_bdt_policy(pcf_session, &request, bdt_result_cb, &w));
    request.num_of_ues = -3;
    ABTS_TRUE(tc, !pcf_session_create_bdt_policy(pcf_session, &request, bdt_result_cb, &w));
    ABTS_INT_EQUAL(tc, before, pcf.requests);
    ABTS_INT_EQUAL(tc, 0, w.calls);

    bdt_pcf_stop(&pcf, pcf_session);
}

/*
 * TS 26.510 clause 5.5.2: desTimeInt of the bdtReqData is populated from the start time of the window on the date of the occurrence and its
 * duration: the TimeWindow of the Create has the start time and the stop time (the end of the window) of the request, as they were given. The
 * Media AF makes the two of them from the date of the occurrence and the duration of the window (src/mediaaf/bdt-schedule.c).
 */
static void test_aa7695d70818_destimeint_of_the_create_is_the_start_and_the_stop_time_of_the_window_of_the_request(abts_case *tc, void *data)
{
    pcf_double_t pcf;
    pcf_session_t *pcf_session = bdt_pcf_start(tc, &pcf);
    pcf_bdt_request_t request;
    cJSON *json, *window;

    if (!pcf_session) return;
    bdt_request_init(&request);
    json = bdt_create_sent(tc, pcf_session, &pcf, &request);
    if (json) {
        window = cJSON_GetObjectItemCaseSensitive(json, "desTimeInt");
        ABTS_TRUE(tc, cJSON_IsObject(window));
        if (window) {
            ABTS_STR_EQUAL(tc, "2030-03-05T00:00:00Z", string_of(window, "startTime") ? string_of(window, "startTime") : "(none)");
            ABTS_STR_EQUAL(tc, "2030-03-05T12:00:00Z", string_of(window, "stopTime") ? string_of(window, "stopTime") : "(none)");
            /* the TimeWindow has these two and nothing else */
            ABTS_INT_EQUAL(tc, 2, cJSON_GetArraySize(window));
        }
        /* the time window is not the other times of the request: no top level startTime or stopTime */
        ABTS_TRUE(tc, bdt_member_absent(json, "startTime") && bdt_member_absent(json, "stopTime"));
        cJSON_Delete(json);
    }
    /* another window, on another date and with other minutes: what was given is what is sent */
    request.start_time = "2031-11-30T22:15:00Z";
    request.stop_time = "2031-12-01T01:45:00Z";
    json = bdt_create_sent(tc, pcf_session, &pcf, &request);
    if (json) {
        window = cJSON_GetObjectItemCaseSensitive(json, "desTimeInt");
        ABTS_TRUE(tc, cJSON_IsObject(window));
        if (window) {
            ABTS_STR_EQUAL(tc, "2031-11-30T22:15:00Z", string_of(window, "startTime") ? string_of(window, "startTime") : "(none)");
            ABTS_STR_EQUAL(tc, "2031-12-01T01:45:00Z", string_of(window, "stopTime") ? string_of(window, "stopTime") : "(none)");
        }
        cJSON_Delete(json);
    }

    bdt_pcf_stop(&pcf, pcf_session);
}

/*
 * TS 26.510 clause 5.5.2: volPerUe of the bdtReqData is populated from the estimatedDataVolumePerUe of the window, which has the total, the
 * downlink and the uplink volume and the duration: the volPerUe of the Create has the volumes and the duration of the request that were given,
 * as whole numbers (also above 32 bits), and has nothing for those that were not given. A request with none of them is not sent (implementation
 * choice, the specification is silent: the library requires at least one of the four).
 */
static void test_15819e775354_volperue_of_the_create_is_the_volumes_and_the_duration_of_the_request(abts_case *tc, void *data)
{
    pcf_double_t pcf;
    pcf_session_t *pcf_session = bdt_pcf_start(tc, &pcf);
    pcf_bdt_request_t request;
    bdt_warn_t w;
    cJSON *json, *volume;
    int before;

    if (!pcf_session) return;
    bdt_request_init(&request);
    /* the four of them */
    request.total_volume = 5000000000LL;
    request.downlink_volume = 3000000000LL;
    request.uplink_volume = 2000000000LL;
    request.duration = 3600;
    json = bdt_create_sent(tc, pcf_session, &pcf, &request);
    if (json) {
        volume = cJSON_GetObjectItemCaseSensitive(json, "volPerUe");
        ABTS_TRUE(tc, cJSON_IsObject(volume));
        if (volume) {
            ABTS_TRUE(tc, bdt_number_is(volume, "totalVolume", 5000000000.0));
            ABTS_TRUE(tc, bdt_number_is(volume, "downlinkVolume", 3000000000.0));
            ABTS_TRUE(tc, bdt_number_is(volume, "uplinkVolume", 2000000000.0));
            ABTS_TRUE(tc, bdt_number_is(volume, "duration", 3600));
            ABTS_INT_EQUAL(tc, 4, cJSON_GetArraySize(volume));
        }
        cJSON_Delete(json);
    }
    /* each of them alone: only that one is there */
    bdt_request_init(&request);
    request.total_volume = -1;
    request.downlink_volume = 750;
    json = bdt_create_sent(tc, pcf_session, &pcf, &request);
    if (json) {
        volume = cJSON_GetObjectItemCaseSensitive(json, "volPerUe");
        ABTS_TRUE(tc, cJSON_IsObject(volume));
        if (volume) {
            ABTS_TRUE(tc, bdt_number_is(volume, "downlinkVolume", 750));
            ABTS_TRUE(tc, bdt_member_absent(volume, "totalVolume") && bdt_member_absent(volume, "uplinkVolume") && bdt_member_absent(volume, "duration"));
        }
        cJSON_Delete(json);
    }
    bdt_request_init(&request);
    request.total_volume = -1;
    request.uplink_volume = 250;
    json = bdt_create_sent(tc, pcf_session, &pcf, &request);
    if (json) {
        volume = cJSON_GetObjectItemCaseSensitive(json, "volPerUe");
        ABTS_TRUE(tc, cJSON_IsObject(volume));
        if (volume) {
            ABTS_TRUE(tc, bdt_number_is(volume, "uplinkVolume", 250));
            ABTS_TRUE(tc, bdt_member_absent(volume, "totalVolume") && bdt_member_absent(volume, "downlinkVolume") && bdt_member_absent(volume, "duration"));
        }
        cJSON_Delete(json);
    }
    bdt_request_init(&request);
    request.total_volume = -1;
    request.duration = 7200;
    json = bdt_create_sent(tc, pcf_session, &pcf, &request);
    if (json) {
        volume = cJSON_GetObjectItemCaseSensitive(json, "volPerUe");
        ABTS_TRUE(tc, cJSON_IsObject(volume));
        if (volume) {
            ABTS_TRUE(tc, bdt_number_is(volume, "duration", 7200));
            ABTS_TRUE(tc, bdt_member_absent(volume, "totalVolume") && bdt_member_absent(volume, "downlinkVolume") && bdt_member_absent(volume, "uplinkVolume"));
        }
        cJSON_Delete(json);
    }
    /* a volume of zero is a volume that was given */
    bdt_request_init(&request);
    request.total_volume = 0;
    json = bdt_create_sent(tc, pcf_session, &pcf, &request);
    if (json) {
        volume = cJSON_GetObjectItemCaseSensitive(json, "volPerUe");
        ABTS_TRUE(tc, cJSON_IsObject(volume) && bdt_number_is(volume, "totalVolume", 0));
        cJSON_Delete(json);
    }
    /* none of the four: nothing is sent to the PCF */
    bdt_request_init(&request);
    request.total_volume = -1;
    memset(&w, 0, sizeof(w));
    w.select_in_callback = -1;
    before = pcf.requests;
    ABTS_TRUE(tc, !pcf_session_create_bdt_policy(pcf_session, &request, bdt_result_cb, &w));
    ABTS_INT_EQUAL(tc, before, pcf.requests);
    ABTS_INT_EQUAL(tc, 0, w.calls);

    bdt_pcf_stop(&pcf, pcf_session);
}

/*
 * Run fn in a child process and return its exit status, or -1 if the child was killed by a signal (-2: no child): a crash of the call that is
 * examined is a failed assertion of the test and not the end of the run of the whole suite.
 */
static int in_child(int (*fn)(void *), void *arg)
{
    pid_t pid;
    int status = 0;

    fflush(NULL);
    pid = fork();
    if (pid < 0) return -2;
    if (pid == 0) _exit(fn(arg));
    if (waitpid(pid, &status, 0) != pid) return -2;
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

typedef struct update_args_s {
    pcf_app_session_t *sess;
    OpenAPI_list_t *media;
} update_args_t;

static int update_in_child(void *arg)
{
    const update_args_t *args = arg;

    return pcf_session_update_app_session(args->sess, args->media) ? 0 : 1;
}

/*
 * An update goes to the application session context that is asked for, whatever the other application sessions of the PCF session are doing: one that
 * the PCF has not answered yet has no identifier (TS 29.514 clause 4.2.3.2: the update is sent to the resource of the context).
 */
static void update_with_pending_sibling_func(abts_case *tc, void *data)
{
    OpenAPI_list_t *media = media_component_rm_new();
    pcf_app_session_t *pending = app_session_new("10.45.0.3", PCF_APP_SESSION_EVENT_TYPE_NONE);
    pcf_app_session_t *created = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    update_args_t args;

    /* the one that was created, with a sibling before it that the PCF has not answered yet */
    created->pcf_app_session_id = ogs_strdup("42");
    args.sess = created;
    args.media = media;
    ABTS_INT_EQUAL(tc, 0, in_child(update_in_child, &args));
    _pcf_app_session_free(created);
    _pcf_app_session_free(pending);
    pcf_media_components_rm_free(media);
}

/* An update of a context that the PCF has not created yet is refused and nothing is sent: the update needs the URI of the resource of the context */
static void update_of_pending_func(abts_case *tc, void *data)
{
    OpenAPI_list_t *media = media_component_rm_new();
    pcf_app_session_t *created = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    pcf_app_session_t *pending = app_session_new("10.45.0.3", PCF_APP_SESSION_EVENT_TYPE_NONE);
    update_args_t args;

    created->pcf_app_session_id = ogs_strdup("42");
    args.sess = pending;
    args.media = media;
    ABTS_INT_EQUAL(tc, 1, in_child(update_in_child, &args));
    _pcf_app_session_free(pending);
    _pcf_app_session_free(created);
    pcf_media_components_rm_free(media);
}

/* The number of blocks of the memory of Open5GS that are held and whose name, the place of their allocation, contains the text */
static int blocks_allocated_at(const char *place)
{
    char *report = NULL, *line, *saveptr = NULL;
    size_t size = 0;
    FILE *f = open_memstream(&report, &size);
    int count = 0;

    ogs_assert(f);
    talloc_report_full(__ogs_talloc_core, f);
    fclose(f);
    for (line = strtok_r(report, "\n", &saveptr); line; line = strtok_r(NULL, "\n", &saveptr))
        if (strstr(line, place)) count++;
    free(report);
    return count;
}

/*
 * A client of the library's own that reaches the notification server of the application session, as the PCF does; *url is the notification URI of the
 * application session (plain HTTP: the configuration of an NF sets this). The caller removes the client.
 */
static ogs_sbi_client_t *notification_client(abts_case *tc, pcf_app_session_t *sess, const char **url)
{
    ogs_sockaddr_t *address = NULL;
    ogs_sbi_client_t *client;
    unsigned int port = 0;
    int i, found = 0;

    ogs_sbi_self()->tls.server.scheme = OpenAPI_uri_scheme_http;
    *url = _pcf_app_session_get_notif_url(sess);
    ABTS_PTR_NOTNULL(tc, *url);
    if (!*url) return NULL;
    for (i = 0; (*url)[i]; i++)
        if ((*url)[i] == ':' && (*url)[i + 1] >= '0' && (*url)[i + 1] <= '9') { port = (unsigned int)atoi(*url + i + 1); found = 1; }
    ABTS_TRUE(tc, found);
    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "127.0.0.1", port, 0));
    client = ogs_sbi_client_add(OpenAPI_uri_scheme_http, NULL, 0, address, NULL);
    ogs_freeaddrinfo(address);
    ABTS_PTR_NOTNULL(tc, client);
    return client;
}

/*
 * TS 29.514 clause 5.5.2: the NF service consumer receives the EventsNotification that the PCF posts to the notification URI and answers it with
 * 204. The notification is read into memory that the library releases when the callbacks have been called: a notification that is received does not
 * leave memory behind for each one that follows.
 */
static void notification_release_func(abts_case *tc, void *data)
{
    static const char *notification = "{\"evSubsUri\":\"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42/events-subscription\","
        "\"evNotifs\":[{\"event\":\"QOS_NOTIF\"}]}";
    ue_network_identifier_t ue;
    ogs_sockaddr_t *address = NULL;
    pcf_app_session_t *sess;
    ogs_sbi_client_t *client;
    outcome_t outcome;
    const char *url;
    char *uri;
    int i, before, after;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "10.45.0.2", 0, 0));
    memset(&ue, 0, sizeof(ue));
    ue.address = address;
    memset(&outcome, 0, sizeof(outcome));
    sess = _pcf_app_session_new(session, &ue, PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF, counting_callback, &outcome, NULL, NULL);
    ogs_freeaddrinfo(address);
    ogs_assert(sess);
    sess->pcf_app_session_id = ogs_strdup("42");

    client = notification_client(tc, sess, &url);
    if (!client) { _pcf_app_session_free(sess); return; }
    uri = ogs_msprintf("%s/notify", url);
    ABTS_INT_EQUAL(tc, 204, post_to(tc, client, uri, notification));
    before = blocks_allocated_at("events_notification.c");
    for (i = 0; i < 3; i++)
        ABTS_INT_EQUAL(tc, 204, post_to(tc, client, uri, notification));
    after = blocks_allocated_at("events_notification.c");
    ABTS_INT_EQUAL(tc, before, after);
    ABTS_INT_EQUAL(tc, EVENT_BIT(OpenAPI_npcf_af_event_QOS_NOTIF), outcome.notifications);
    ogs_free(uri);
    ogs_sbi_client_remove(client);
    _pcf_app_session_free(sess);
}

/* The request of an operation ends without an answer of the PCF, as the client of the library reports it: OGS_ERROR (no connection) or OGS_TIMEUP (no answer in time) */
static void no_answer_with(abts_case *tc, pcf_app_session_t *sess, int state)
{
    ogs_event_t *e = ogs_event_new(OGS_EVENT_SBI_CLIENT);

    ogs_assert(e);
    e->sbi.response = NULL;
    e->sbi.data = sess;
    e->sbi.state = state;
    ABTS_TRUE(tc, pcf_session_process_event(e));
    ogs_event_free(e);
}

/*
 * What the application is told when the PCF does not answer (no connection, or no answer in time). The result callback is called once for each operation
 * that was started, and "After a failed create, after a delete and after a termination the library releases the application session": the object of a
 * context that exists in the PCF stays after an update or a change of the events subscription that failed, as the PCF has not changed it (TS 29.514
 * clauses 4.2.3.2 and 4.2.6.2), and a deletion that the PCF has not answered is not reported as done: the context may still be there.
 */
static void no_answer_func(abts_case *tc, void *data)
{
    static const struct {
        pcf_app_session_operation_t operation;
        bool has_id;
        int state;
        bool released;      /* the object is released after the callback (a failed create, a delete) */
        bool kept;          /* the object stays (an update, a change of the subscription that failed) */
        bool success;
    } cases[] = {
        {PCF_APP_SESSION_OP_UPDATE, true, OGS_ERROR, false, true, false},
        {PCF_APP_SESSION_OP_UPDATE, true, OGS_TIMEUP, false, true, false},
        {PCF_APP_SESSION_OP_EVENTS, true, OGS_ERROR, false, true, false},
        {PCF_APP_SESSION_OP_EVENTS, true, OGS_TIMEUP, false, true, false},
        {PCF_APP_SESSION_OP_CREATE, false, OGS_ERROR, true, false, false},
        {PCF_APP_SESSION_OP_CREATE, false, OGS_TIMEUP, true, false, false},
        {PCF_APP_SESSION_OP_DELETE, true, OGS_ERROR, true, false, false},
        {PCF_APP_SESSION_OP_DELETE, true, OGS_TIMEUP, false, false, false},
    };
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
        outcome_t outcome;

        memset(&outcome, 0, sizeof(outcome));
        if (cases[i].has_id) sess->pcf_app_session_id = ogs_strdup("42");
        sess->result.callback = result_callback;
        sess->result.user_data = &outcome;
        sess->operation = cases[i].operation;
        no_answer_with(tc, sess, cases[i].state);
        ABTS_INT_EQUAL(tc, 1, outcome.calls);
        ABTS_INT_EQUAL(tc, cases[i].operation, outcome.operation);
        ABTS_INT_EQUAL(tc, cases[i].success, outcome.success);
        ABTS_INT_EQUAL(tc, 0, outcome.http_status);
        if (cases[i].released) ABTS_TRUE(tc, !_pcf_app_session_exists(sess));
        if (cases[i].kept) ABTS_TRUE(tc, _pcf_app_session_exists(sess));
        if (_pcf_app_session_exists(sess)) _pcf_app_session_free(sess);
    }
}

typedef struct events_wait_s {
    const outcome_t *outcome;
    int calls;
} events_wait_t;

static bool events_answered(void *context)
{
    const events_wait_t *wait = context;

    return wait->outcome->calls >= wait->calls;
}

/* One subscription to an event through the library; the PCF of the test answers with the status (an answer with a body for an error); returns what the call returned */
static bool subscribe_and_wait(abts_case *tc, pcf_double_t *pcf, pcf_app_session_t *sess, outcome_t *outcome, OpenAPI_npcf_af_event_e event, int status)
{
    OpenAPI_events_subsc_req_data_t *subsc = subsc_new(1, &event);
    events_wait_t wait;
    bool rv;

    pcf->answer_status = status;
    pcf->answer_body = status >= 300 ? "{\"title\":\"Internal Server Error\",\"status\":500}" : NULL;
    wait.outcome = outcome;
    wait.calls = outcome->calls + 1;
    rv = pcf_app_session_subscribe_event(sess, subsc, counting_callback, outcome);
    pump(pcf, events_answered, &wait);
    subsc_free(subsc);
    return rv;
}

/*
 * A subscription to events that the PCF did not accept, or did not answer, is not held by the library as if it were one: the PUT request carries the
 * complete list of the subscribed events (TS 29.514 clause 4.2.6.2), so a later request for the same event has to send it again, and the
 * callback registered for it is not left for an event that the PCF does not report.
 */
static void subscribe_refused_func(abts_case *tc, void *data)
{
    pcf_double_t pcf;
    pcf_session_t *pcf_session = bdt_pcf_start(tc, &pcf);
    pcf_app_session_t *sess;
    pcf_app_session_options_t options;
    ogs_sbi_request_t *request;
    outcome_t outcome;
    int callbacks;

    sess = app_session_new_on(pcf_session, "10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    memset(&options, 0, sizeof(options));
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    if (request) ogs_sbi_request_free(request);
    sess->pcf_app_session_id = ogs_strdup("42");
    sess->policyauthorization_features = PCF_LIB_FEATURES;
    memset(&outcome, 0, sizeof(outcome));
    sess->result.callback = result_callback;
    sess->result.user_data = &outcome;

    /* an event that the PCF accepted */
    ABTS_TRUE(tc, subscribe_and_wait(tc, &pcf, sess, &outcome, OpenAPI_npcf_af_event_QOS_NOTIF, 204));
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_TRUE(tc, outcome.success);
    ABTS_STR_EQUAL(tc, "PUT", pcf.method);
    callbacks = (int)ogs_list_count(&sess->pcf_event_notifications);
    ABTS_INT_EQUAL(tc, 1, put_events(tc, sess));

    /* one that the PCF refused: the events and the callbacks are as they were */
    ABTS_TRUE(tc, subscribe_and_wait(tc, &pcf, sess, &outcome, OpenAPI_npcf_af_event_USAGE_REPORT, 500));
    ABTS_INT_EQUAL(tc, 2, outcome.calls);
    ABTS_TRUE(tc, !outcome.success);
    ABTS_INT_EQUAL(tc, 2, pcf.requests);
    ABTS_INT_EQUAL(tc, callbacks, (int)ogs_list_count(&sess->pcf_event_notifications));
    ABTS_INT_EQUAL(tc, 1, put_events(tc, sess));

    /* the same event again is sent again, and now accepted: it is held */
    ABTS_TRUE(tc, subscribe_and_wait(tc, &pcf, sess, &outcome, OpenAPI_npcf_af_event_USAGE_REPORT, 204));
    ABTS_INT_EQUAL(tc, 3, outcome.calls);
    ABTS_TRUE(tc, outcome.success);
    ABTS_INT_EQUAL(tc, 3, pcf.requests);
    ABTS_INT_EQUAL(tc, callbacks + 1, (int)ogs_list_count(&sess->pcf_event_notifications));
    ABTS_INT_EQUAL(tc, 2, put_events(tc, sess));

    /* a PCF that cannot be reached (nothing listens at the address of the PCF session of the test): the same */
    _pcf_app_session_free(sess);
    sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
    memset(&options, 0, sizeof(options));
    request = pcf_policyauthorization_request_create(sess, NULL, &options);
    if (request) ogs_sbi_request_free(request);
    sess->pcf_app_session_id = ogs_strdup("42");
    sess->policyauthorization_features = PCF_LIB_FEATURES;
    memset(&outcome, 0, sizeof(outcome));
    sess->result.callback = result_callback;
    sess->result.user_data = &outcome;
    callbacks = (int)ogs_list_count(&sess->pcf_event_notifications);
    ABTS_TRUE(tc, subscribe_and_wait(tc, &pcf, sess, &outcome, OpenAPI_npcf_af_event_USAGE_REPORT, 204));
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_TRUE(tc, !outcome.success);
    ABTS_INT_EQUAL(tc, callbacks, (int)ogs_list_count(&sess->pcf_event_notifications));
    ABTS_TRUE(tc, sess->pcf_app_session_context_requested->asc_req_data->ev_subsc == NULL);
    ABTS_TRUE(tc, subscribe_and_wait(tc, &pcf, sess, &outcome, OpenAPI_npcf_af_event_USAGE_REPORT, 204));
    ABTS_INT_EQUAL(tc, 2, outcome.calls);

    /* and a PCF that does not answer in time: the request is made as the library makes it, and the end of its time comes */
    {
        static const OpenAPI_npcf_af_event_e usage[] = {OpenAPI_npcf_af_event_QOS_NOTIF};
        OpenAPI_events_subsc_req_data_t *subsc = subsc_new(1, usage);
        pcf_event_notification_t *node;

        callbacks = (int)ogs_list_count(&sess->pcf_event_notifications);
        _pcf_app_session_events_hold(sess, _pcf_app_session_events_copy(sess));
        _pcf_app_session_add_event_notification(sess, PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF, counting_callback, &outcome);
        node = ogs_list_last(&sess->pcf_event_notifications);
        node->pending = true;
        ABTS_INT_EQUAL(tc, 1, merge_event_subsc_to_app_session_context(sess, subsc));
        subsc_free(subsc);
        ABTS_INT_EQUAL(tc, 1, put_events(tc, sess));
        sess->operation = PCF_APP_SESSION_OP_EVENTS;
        no_answer_with(tc, sess, OGS_TIMEUP);
        ABTS_INT_EQUAL(tc, 3, outcome.calls);
        ABTS_INT_EQUAL(tc, callbacks, (int)ogs_list_count(&sess->pcf_event_notifications));
        ABTS_TRUE(tc, sess->pcf_app_session_context_requested->asc_req_data->ev_subsc == NULL);
    }

    _pcf_app_session_free(sess);
    bdt_pcf_stop(&pcf, pcf_session);
}

/*
 * Every request to the notification server gets an answer, also one whose path is not that of any notification: with fewer than the two segments
 * of a service name and an API version the header cannot be read, and the PCF that sent it waits for its answer (TS 29.500 clause 5.2.7.1,
 * the server answers with a status code of the 4xx class when it cannot process the request).
 */
static void short_path_func(abts_case *tc, void *data)
{
    ue_network_identifier_t ue;
    ogs_sockaddr_t *address = NULL;
    pcf_app_session_t *sess;
    ogs_sbi_client_t *client;
    outcome_t outcome;
    char *uri = NULL;
    const char *url;
    unsigned int port = 0;
    int i, found = 0;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "10.45.0.2", 0, 0));
    memset(&ue, 0, sizeof(ue));
    ue.address = address;
    memset(&outcome, 0, sizeof(outcome));
    sess = _pcf_app_session_new(session, &ue, PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF, counting_callback, &outcome, NULL, NULL);
    ogs_freeaddrinfo(address);
    ogs_assert(sess);
    sess->pcf_app_session_id = ogs_strdup("42");

    ogs_sbi_self()->tls.server.scheme = OpenAPI_uri_scheme_http;
    url = _pcf_app_session_get_notif_url(sess);
    ABTS_PTR_NOTNULL(tc, url);
    if (!url) { _pcf_app_session_free(sess); return; }
    for (i = 0; url[i]; i++)
        if (url[i] == ':' && url[i + 1] >= '0' && url[i + 1] <= '9') { port = (unsigned int)atoi(url + i + 1); found = 1; }
    ABTS_TRUE(tc, found);
    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "127.0.0.1", port, 0));
    client = ogs_sbi_client_add(OpenAPI_uri_scheme_http, NULL, 0, address, NULL);
    ogs_freeaddrinfo(address);
    ABTS_PTR_NOTNULL(tc, client);
    if (!client) { _pcf_app_session_free(sess); return; }

    uri = ogs_msprintf("http://127.0.0.1:%u/", port);
    ABTS_INT_EQUAL(tc, 400, post_to(tc, client, uri, "{}"));
    ogs_free(uri);
    uri = ogs_msprintf("http://127.0.0.1:%u/npcf-policyauthorization", port);
    ABTS_INT_EQUAL(tc, 400, post_to(tc, client, uri, "{}"));
    ogs_free(uri);
    /* and the notification server goes on with what it is sent next */
    uri = ogs_msprintf("%s/notify", url);
    ABTS_INT_EQUAL(tc, 204, post_to(tc, client, uri, "{\"evSubsUri\":\"http://127.0.0.13:7777/npcf-policyauthorization/v1/app-sessions/42/events-subscription\","
                                    "\"evNotifs\":[{\"event\":\"QOS_NOTIF\"}]}"));
    ogs_free(uri);
    ABTS_INT_EQUAL(tc, EVENT_BIT(OpenAPI_npcf_af_event_QOS_NOTIF), outcome.notifications);

    ogs_sbi_client_remove(client);
    _pcf_app_session_free(sess);
}

/*
 * The Location of the answer to a Create may be a relative URI reference, resolved against the target URI of the POST (TS 29.501 clause
 * 4.6.1.1.1.2): the later requests about the policy go to the resource that it names, on the PCF of the session.
 */
static void bdt_relative_location_func(abts_case *tc, void *data)
{
    static const char *locations[] = {"bdtpolicies/p1", "/npcf-bdtpolicycontrol/v1/bdtpolicies/p1"};
    size_t i;

    for (i = 0; i < sizeof(locations) / sizeof(locations[0]); i++) {
        pcf_double_t pcf;
        pcf_session_t *pcf_session = bdt_pcf_start(tc, &pcf);
        pcf_bdt_request_t request;
        bdt_warn_t w;
        char expected[160];

        if (!pcf_session) return;
        bdt_request_init(&request);
        memset(&w, 0, sizeof(w));
        w.select_in_callback = -1;
        pcf.answer_status = 201;
        pcf.answer_location = locations[i];
        pcf.answer_body = BDT_ANSWER("15", "");
        ABTS_TRUE(tc, pcf_session_create_bdt_policy(pcf_session, &request, bdt_result_cb, &w));
        wait_for_result(tc, &pcf, &w, 1);
        ABTS_TRUE(tc, w.success);
        ABTS_PTR_NOTNULL(tc, w.policy);
        if (w.policy) {
            const char *uri = pcf_bdt_policy_get_uri(w.policy);

            snprintf(expected, sizeof(expected), "http://127.0.0.1:%u/npcf-bdtpolicycontrol/v1/bdtpolicies/p1", pcf.port);
            ABTS_STR_EQUAL(tc, expected, uri ? uri : "(none)");

            /* the request about the policy goes to that resource */
            pcf.answer_status = 204;
            pcf.answer_location = NULL;
            pcf.answer_body = NULL;
            pcf.requests = 0;
            pcf_bdt_policy_free(w.policy);
            wait_for_result(tc, &pcf, &w, 2);
            ABTS_INT_EQUAL(tc, 1, pcf.requests);
            ABTS_STR_EQUAL(tc, "DELETE", pcf.method);
            ABTS_TRUE(tc, bdt_ends_with(pcf.uri, "/npcf-bdtpolicycontrol/v1/bdtpolicies/p1"));
        }
        bdt_pcf_stop(&pcf, pcf_session);
    }
}

typedef struct odd_s {
    abts_case *tc;
    pcf_app_session_operation_t operation;
    const char *method;
    const char *path;
    int status;
    const char *location;
    const char *content;
} odd_t;

/* One answer of the PCF with the content that the case names, to an application session context in the state that its operation needs */
static int odd_in_child(void *arg)
{
    const odd_t *odd = arg;
    pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF);
    outcome_t outcome;

    memset(&outcome, 0, sizeof(outcome));
    if (odd->operation != PCF_APP_SESSION_OP_CREATE) sess->pcf_app_session_id = ogs_strdup("42");
    sess->result.callback = result_callback;
    sess->result.user_data = &outcome;
    sess->operation = odd->operation;
    answer(odd->tc, sess, odd->method, odd->path, odd->status, odd->location, odd->content);
    return outcome.calls == 1 ? 0 : 1;
}

typedef struct odd_bdt_s {
    abts_case *tc;
    pcf_bdt_operation_t operation;
    const char *method;
    int status;
    const char *location;
    const char *content;
} odd_bdt_t;

static int odd_bdt_in_child(void *arg)
{
    const odd_bdt_t *odd = arg;
    bdt_outcome_t outcome;
    pcf_bdt_policy_t *policy;

    memset(&outcome, 0, sizeof(outcome));
    policy = _pcf_bdt_policy_new(session, odd->operation, bdt_callback, &outcome);
    if (!policy) return 2;
    if (odd->operation != PCF_BDT_OP_CREATE) policy->uri = ogs_strdup("http://127.0.0.13:7777/npcf-bdtpolicycontrol/v1/bdtpolicies/1");
    if (odd->operation == PCF_BDT_OP_SELECT) policy->pending_selected = 1;
    bdt_answer(odd->tc, policy, odd->method, odd->status, odd->location, odd->content);
    return outcome.calls == 1 ? 0 : 1;
}

/*
 * What the PCF answers is not always what its API says: an answer with no body, with a body that is not JSON or is not the data type, must end the
 * operation (the callback is called once) and not stop the application. Each answer is handled in a child process, so that a crash of the library is a
 * failed assertion and not the end of the run.
 */
static void odd_answers_func(abts_case *tc, void *data)
{
    static const char *bodies[] = {NULL, "", "not json", "{}", "[]", "null", "{\"ascReqData\":{}}", "{\"ascReqData\":{\"notifUri\":\"x\"}}",
                                   "{\"evSubsUri\":1}", "{\"evNotifs\":[{}]}", "{\"evsNotif\":{\"evNotifs\":[{\"event\":\"QOS_NOTIF\"}]}}"};
    static const struct {
        pcf_app_session_operation_t operation;
        const char *method, *path;
        int status;
        const char *location;
    } steps[] = {
        {PCF_APP_SESSION_OP_CREATE, "POST", "app-sessions", 201, CREATED_URI},
        {PCF_APP_SESSION_OP_CREATE, "POST", "app-sessions", 201, NULL},
        {PCF_APP_SESSION_OP_UPDATE, "PATCH", "app-sessions/42", 200, NULL},
        {PCF_APP_SESSION_OP_DELETE, "POST", "app-sessions/42/delete", 200, NULL},
        {PCF_APP_SESSION_OP_EVENTS, "PUT", "app-sessions/42/events-subscription", 200, NULL},
        {PCF_APP_SESSION_OP_EVENTS, "PUT", "app-sessions/42/events-subscription", 201, CREATED_URI "/events-subscription"},
    };
    size_t i, j;

    for (i = 0; i < sizeof(steps) / sizeof(steps[0]); i++) {
        for (j = 0; j < sizeof(bodies) / sizeof(bodies[0]); j++) {
            odd_t odd;
            int status;

            odd.tc = tc;
            odd.operation = steps[i].operation;
            odd.method = steps[i].method;
            odd.path = steps[i].path;
            odd.status = steps[i].status;
            odd.location = steps[i].location;
            odd.content = bodies[j];
            status = in_child(odd_in_child, &odd);
            ABTS_INT_EQUAL(tc, 0, status);
        }
    }

    /* the same for the answers about a BDT policy */
    {
        static const struct {
            pcf_bdt_operation_t operation;
            const char *method;
            int status;
            const char *location;
        } bdt_steps[] = {
            {PCF_BDT_OP_CREATE, "POST", 201, "http://127.0.0.13:7777/npcf-bdtpolicycontrol/v1/bdtpolicies/1"},
            {PCF_BDT_OP_CREATE, "POST", 201, NULL},
            {PCF_BDT_OP_CREATE, "POST", 303, NULL},
            {PCF_BDT_OP_GET, "GET", 200, NULL},
            {PCF_BDT_OP_SELECT, "PATCH", 200, NULL},
            {PCF_BDT_OP_WARNING, "PATCH", 200, NULL},
            {PCF_BDT_OP_DELETE, "DELETE", 200, NULL},
        };

        for (i = 0; i < sizeof(bdt_steps) / sizeof(bdt_steps[0]); i++) {
            for (j = 0; j < sizeof(bodies) / sizeof(bodies[0]); j++) {
                odd_bdt_t odd;

                odd.tc = tc;
                odd.operation = bdt_steps[i].operation;
                odd.method = bdt_steps[i].method;
                odd.status = bdt_steps[i].status;
                odd.location = bdt_steps[i].location;
                odd.content = bodies[j];
                ABTS_INT_EQUAL(tc, 0, in_child(odd_bdt_in_child, &odd));
            }
        }
    }
}

/* An application session context with its notification URL, and a client that reaches the notification server (plain HTTP, on the loopback interface) */
static bool notification_endpoint(abts_case *tc, outcome_t *outcome, pcf_app_session_t **sess, ogs_sbi_client_t **client)
{
    ue_network_identifier_t ue;
    ogs_sockaddr_t *address = NULL;
    const char *url;
    unsigned int port = 0;
    int j, found = 0;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "10.45.0.2", 0, 0));
    memset(&ue, 0, sizeof(ue));
    ue.address = address;
    *sess = _pcf_app_session_new(session, &ue, PCF_APP_SESSION_EVENT_TYPE_QOS_NOTIF | PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING |
                                 PCF_APP_SESSION_EVENT_TYPE_USAGE_REPORT, counting_callback, outcome, NULL, NULL);
    ogs_freeaddrinfo(address);
    ogs_assert(*sess);
    (*sess)->pcf_app_session_id = ogs_strdup("42");

    ogs_sbi_self()->tls.server.scheme = OpenAPI_uri_scheme_http;
    url = _pcf_app_session_get_notif_url(*sess);
    ABTS_PTR_NOTNULL(tc, url);
    if (!url) return false;
    for (j = 0; url[j]; j++)
        if (url[j] == ':' && url[j + 1] >= '0' && url[j + 1] <= '9') { port = (unsigned int)atoi(url + j + 1); found = 1; }
    ABTS_TRUE(tc, found);
    ogs_assert(OGS_OK == ogs_getaddrinfo(&address, AF_UNSPEC, "127.0.0.1", port, 0));
    *client = ogs_sbi_client_add(OpenAPI_uri_scheme_http, NULL, 0, address, NULL);
    ogs_freeaddrinfo(address);
    ABTS_PTR_NOTNULL(tc, *client);
    return *client != NULL;
}

/*
 * What the PCF posts to the notification URI is not always what its API says either: a notification or a termination request with no body, with a body
 * that is not JSON or is not the data type, is answered (with 204, or with 400 where the body is needed and cannot be used) and the application goes on.
 */
static void odd_notifications_func(abts_case *tc, void *data)
{
    static const char *bodies[] = {NULL, "", "not json", "[]", "null", "{}", "{\"evSubsUri\":\"x\"}", "{\"evSubsUri\":\"x\",\"evNotifs\":[]}",
                                   "{\"evSubsUri\":\"x\",\"evNotifs\":null}", "{\"evSubsUri\":\"x\",\"evNotifs\":[{}]}",
                                   "{\"evSubsUri\":\"x\",\"evNotifs\":[{\"event\":\"QOS_NOTIF\"},null]}",
                                   "{\"evSubsUri\":\"x\",\"evNotifs\":[{\"event\":\"QOS_MONITORING\",\"qosMonReports\":[{}]}]}",
                                   "{\"evSubsUri\":\"x\",\"evNotifs\":[{\"event\":\"USAGE_REPORT\",\"usgRpts\":[{}]}]}"};
    size_t i;

    for (i = 0; i < sizeof(bodies) / sizeof(bodies[0]); i++) {
        outcome_t outcome;
        pcf_app_session_t *sess = NULL;
        ogs_sbi_client_t *client = NULL;
        char *uri;
        int status;

        memset(&outcome, 0, sizeof(outcome));
        if (!notification_endpoint(tc, &outcome, &sess, &client)) { if (sess) _pcf_app_session_free(sess); return; }

        uri = ogs_msprintf("%s/notify", _pcf_app_session_get_notif_url(sess));
        status = post_to(tc, client, uri, bodies[i]);
        ABTS_TRUE(tc, status == 204 || status == 400);
        ogs_free(uri);
        ABTS_TRUE(tc, _pcf_app_session_exists(sess));

        /* the termination request is answered with 204 whatever its body is, and the context is ended */
        uri = ogs_msprintf("%s/terminate", _pcf_app_session_get_notif_url(sess));
        ABTS_INT_EQUAL(tc, 204, post_to(tc, client, uri, bodies[i]));
        ogs_free(uri);
        {
            bool never = false;
            ogs_time_t end = ogs_time_now() + ogs_time_from_msec(3000);

            while (_pcf_app_session_exists(sess) && ogs_time_now() < end)
                run_events(&never, 50);
        }
        ABTS_TRUE(tc, !_pcf_app_session_exists(sess));
        if (_pcf_app_session_exists(sess)) _pcf_app_session_free(sess);
        ogs_sbi_client_remove(client);
    }
}

/*
 * An answer of the PCF that cannot be read (a body that is not JSON, as a gateway puts into an error answer) is no answer that the application can
 * use: the result says so as it does when none came (status 0, no details of an earlier answer, not a success), an operation that changed the
 * events subscription gives its events back, and the deletion that was asked for ends the object as every other answer to it does.
 */
static void unusable_answer_func(abts_case *tc, void *data)
{
    static const struct {
        pcf_app_session_operation_t operation;
        const char *method, *path;
        int status;
        bool released;      /* the object is released after the callback */
    } cases[] = {
        {PCF_APP_SESSION_OP_UPDATE, "PATCH", "app-sessions/42", 200, false},
        {PCF_APP_SESSION_OP_UPDATE, "PATCH", "app-sessions/42", 502, false},
        {PCF_APP_SESSION_OP_EVENTS, "PUT", "app-sessions/42/events-subscription", 200, false},
        {PCF_APP_SESSION_OP_EVENTS, "PUT", "app-sessions/42/events-subscription", 502, false},
        {PCF_APP_SESSION_OP_DELETE, "POST", "app-sessions/42/delete", 502, true},
    };
    static const OpenAPI_npcf_af_event_e usage[] = {OpenAPI_npcf_af_event_USAGE_REPORT};
    size_t i;

    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        pcf_app_session_t *sess = app_session_new("10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
        pcf_app_session_options_t options;
        ogs_sbi_request_t *request;
        outcome_t outcome;
        int callbacks;

        memset(&outcome, 0, sizeof(outcome));
        memset(&options, 0, sizeof(options));
        request = pcf_policyauthorization_request_create(sess, NULL, &options);
        if (request) ogs_sbi_request_free(request);
        sess->pcf_app_session_id = ogs_strdup("42");
        sess->result.callback = result_callback;
        sess->result.user_data = &outcome;
        /* what the answer to the operation before this one left behind */
        sess->last_status = 200;
        sess->problem_cause = ogs_strdup("EARLIER_CAUSE");
        sess->retry_after = 30;
        callbacks = (int)ogs_list_count(&sess->pcf_event_notifications);
        if (cases[i].operation == PCF_APP_SESSION_OP_EVENTS) {
            /* the events subscription as pcf_app_session_subscribe_event() leaves it while the PCF has not answered */
            OpenAPI_events_subsc_req_data_t *subsc = subsc_new(1, usage);
            pcf_event_notification_t *node;

            _pcf_app_session_events_hold(sess, _pcf_app_session_events_copy(sess));
            _pcf_app_session_add_event_notification(sess, PCF_APP_SESSION_EVENT_TYPE_USAGE_REPORT, counting_callback, &outcome);
            node = ogs_list_last(&sess->pcf_event_notifications);
            node->pending = true;
            ABTS_INT_EQUAL(tc, 1, merge_event_subsc_to_app_session_context(sess, subsc));
            subsc_free(subsc);
        }
        sess->operation = cases[i].operation;
        answer(tc, sess, cases[i].method, cases[i].path, cases[i].status, NULL, "<html>bad gateway</html>");
        ABTS_INT_EQUAL(tc, 1, outcome.calls);
        ABTS_INT_EQUAL(tc, cases[i].operation, outcome.operation);
        ABTS_TRUE(tc, !outcome.success);
        ABTS_INT_EQUAL(tc, 0, outcome.http_status);
        ABTS_STR_EQUAL(tc, "", outcome.problem_cause);
        ABTS_INT_EQUAL(tc, -1, outcome.retry_after);
        if (cases[i].released) {
            ABTS_TRUE(tc, !_pcf_app_session_exists(sess));
        } else if (_pcf_app_session_exists(sess)) {
            if (cases[i].operation == PCF_APP_SESSION_OP_EVENTS) {
                ABTS_INT_EQUAL(tc, callbacks, (int)ogs_list_count(&sess->pcf_event_notifications));
                ABTS_TRUE(tc, sess->pcf_app_session_context_requested->asc_req_data->ev_subsc == NULL);
            }
        } else {
            ABTS_TRUE(tc, false);
        }
        if (_pcf_app_session_exists(sess)) _pcf_app_session_free(sess);
    }
}

/* One subscription to an event; the PCF of the test answers with the status and the body that are given (the body need not be JSON) */
static bool subscribe_with_body(abts_case *tc, pcf_double_t *pcf, pcf_app_session_t *sess, outcome_t *outcome, OpenAPI_npcf_af_event_e event, int status,
                                const char *body)
{
    OpenAPI_events_subsc_req_data_t *subsc = subsc_new(1, &event);
    events_wait_t wait;
    bool rv;

    pcf->answer_status = status;
    pcf->answer_body = body;
    wait.outcome = outcome;
    wait.calls = outcome->calls + 1;
    rv = pcf_app_session_subscribe_event(sess, subsc, counting_callback, outcome);
    pump(pcf, events_answered, &wait);
    subsc_free(subsc);
    return rv;
}

/*
 * An answer to the change of the events subscription that the library cannot read is not an acceptance: the requester is told that it failed, the event
 * and its callback are not held, and the same event is sent again when it is asked for again (the PUT request carries the complete list of the
 * subscribed events, TS 29.514 clause 4.2.6.2).
 */
static void unusable_events_func(abts_case *tc, void *data)
{
    static const struct {
        int status;
        const char *body;
    } answers[] = {
        {200, "not json"},
        {502, "<html>bad gateway</html>"},
    };
    pcf_double_t pcf;
    pcf_session_t *pcf_session = bdt_pcf_start(tc, &pcf);
    size_t i;

    for (i = 0; i < sizeof(answers) / sizeof(answers[0]); i++) {
        pcf_app_session_t *sess = app_session_new_on(pcf_session, "10.45.0.2", PCF_APP_SESSION_EVENT_TYPE_NONE);
        pcf_app_session_options_t options;
        ogs_sbi_request_t *request;
        outcome_t outcome;
        int callbacks, requests;

        memset(&options, 0, sizeof(options));
        request = pcf_policyauthorization_request_create(sess, NULL, &options);
        if (request) ogs_sbi_request_free(request);
        sess->pcf_app_session_id = ogs_strdup("42");
        sess->policyauthorization_features = PCF_LIB_FEATURES;
        memset(&outcome, 0, sizeof(outcome));
        sess->result.callback = result_callback;
        sess->result.user_data = &outcome;
        callbacks = (int)ogs_list_count(&sess->pcf_event_notifications);
        requests = pcf.requests;

        ABTS_TRUE(tc, subscribe_with_body(tc, &pcf, sess, &outcome, OpenAPI_npcf_af_event_QOS_NOTIF, answers[i].status, answers[i].body));
        ABTS_INT_EQUAL(tc, 1, outcome.calls);
        ABTS_TRUE(tc, !outcome.success);
        ABTS_INT_EQUAL(tc, 0, outcome.http_status);
        ABTS_INT_EQUAL(tc, requests + 1, pcf.requests);
        ABTS_INT_EQUAL(tc, callbacks, (int)ogs_list_count(&sess->pcf_event_notifications));
        ABTS_TRUE(tc, sess->pcf_app_session_context_requested->asc_req_data->ev_subsc == NULL);

        /* the same event again is sent again, and the PCF accepts it this time */
        ABTS_TRUE(tc, subscribe_with_body(tc, &pcf, sess, &outcome, OpenAPI_npcf_af_event_QOS_NOTIF, 204, NULL));
        ABTS_INT_EQUAL(tc, 2, outcome.calls);
        ABTS_TRUE(tc, outcome.success);
        ABTS_INT_EQUAL(tc, requests + 2, pcf.requests);
        ABTS_INT_EQUAL(tc, callbacks + 1, (int)ogs_list_count(&sess->pcf_event_notifications));
        ABTS_INT_EQUAL(tc, 1, put_events(tc, sess));
        _pcf_app_session_free(sess);
    }
    bdt_pcf_stop(&pcf, pcf_session);
}

/* The answer of the NRF to the discovery of the PCF of a BDT policy, as the client of the library hands it over (the transaction is named by its id) */
static void bdt_nrf_answer(abts_case *tc, ogs_sbi_xact_t *xact, const char *content)
{
    ogs_event_t *e = ogs_event_new(OGS_EVENT_SBI_CLIENT);
    ogs_sbi_response_t *response = ogs_sbi_response_new();

    ogs_assert(e && response);
    response->status = 200;
    response->h.method = ogs_strdup(OGS_SBI_HTTP_METHOD_GET);
    response->h.uri = ogs_strdup("http://127.0.0.10:7777/nnrf-disc/v1/nf-instances");
    if (content) {
        response->http.content = ogs_strdup(content);
        response->http.content_length = strlen(content);
        ogs_sbi_header_set(response->http.headers, OGS_SBI_CONTENT_TYPE, OGS_SBI_CONTENT_JSON_TYPE);
    }
    e->sbi.response = response;
    e->sbi.data = OGS_UINT_TO_POINTER(xact->id);
    e->sbi.state = OGS_OK;
    ABTS_TRUE(tc, pcf_session_process_event(e));
    ogs_event_free(e);
}

/* The first request of a BDT policy whose PCF is looked for in the NRF, as the library builds it: no URI, the service name and the API version */
static ogs_sbi_request_t *bdt_nrf_request(void *context, void *data)
{
    ogs_sbi_message_t message;

    memset(&message, 0, sizeof(message));
    message.h.method = (char *)OGS_SBI_HTTP_METHOD_POST;
    message.h.service.name = (char *)OpenAPI_service_name_ToString(OpenAPI_service_name_npcf_bdtpolicycontrol);
    message.h.api.version = (char *)OGS_SBI_API_V1;
    message.h.resource.component[0] = (char *)OGS_SBI_RESOURCE_NAME_BDT_POLICIES;
    return ogs_sbi_build_request(&message);
}

typedef struct bdt_nrf_args_s {
    abts_case *tc;
    const char *content;
} bdt_nrf_args_t;

/*
 * A BDT policy that waits for the answer of the NRF to the discovery of its PCF, which has the content that is given. The exit status is 0 if the
 * requester was told once that the policy failed, and the policy and its transaction are gone.
 */
static int bdt_nrf_in_child(void *arg)
{
    const bdt_nrf_args_t *args = arg;
    bdt_outcome_t outcome;
    pcf_bdt_policy_t *policy;
    ogs_sbi_xact_t *xact;
    ogs_pool_id_t xact_id;
    int blocks = blocks_allocated_at("pcf-bdt.c");

    /* the clients of the NFs that the NRF names are plain HTTP here (the configuration of an NF sets this) */
    ogs_sbi_self()->tls.client.scheme = OpenAPI_uri_scheme_http;
    memset(&outcome, 0, sizeof(outcome));
    policy = _pcf_bdt_policy_new(NULL, PCF_BDT_OP_CREATE, bdt_callback, &outcome);
    if (!policy) return 10;
    xact = ogs_sbi_xact_add(OGS_INVALID_POOL_ID, &policy->sbi, OpenAPI_service_name_npcf_bdtpolicycontrol, NULL, bdt_nrf_request, policy, NULL);
    if (!xact) return 11;
    policy->xact = xact;
    xact_id = xact->id;
    bdt_nrf_answer(args->tc, xact, args->content);
    if (outcome.calls != 1 || outcome.operation != PCF_BDT_OP_CREATE || outcome.success || outcome.http_status != 0) return 12;
    if (blocks_allocated_at("pcf-bdt.c") != blocks) return 13;
    if (ogs_sbi_xact_find_by_id(xact_id)) return 14;
    return 0;
}

/*
 * The answer of the NRF to the discovery of the PCF of a BDT policy is another network function's: one that has no SearchResult, or names a PCF whose
 * service the request cannot be sent to, ends the policy and the requester is told, as for an NRF that knows no PCF (the creation of a BDT policy is
 * requested at the PCF, TS 29.554 clause 4.2.2.2, and with none to send the request to the creation has failed).
 */
static void bdt_discovery_answer_func(abts_case *tc, void *data)
{
    static const char no_pcf[] = "{\"validityPeriod\":100,\"nfInstances\":[]}";
    /* a PCF that offers the BDT policy control service in version 2 only: the request of version 1 has no client to go to */
    static const char other_version[] = "{\"validityPeriod\":100,\"nfInstances\":[{\"nfInstanceId\":\"22222222-2222-4222-8222-222222222222\","
        "\"nfType\":\"PCF\",\"nfStatus\":\"REGISTERED\",\"ipv4Addresses\":[\"127.0.0.13\"],\"nfServices\":[{\"serviceInstanceId\":\"1\","
        "\"serviceName\":\"npcf-bdtpolicycontrol\",\"versions\":[{\"apiVersionInUri\":\"v2\",\"apiFullVersion\":\"2.0.0\"}],\"scheme\":\"http\","
        "\"nfServiceStatus\":\"REGISTERED\",\"ipEndPoints\":[{\"ipv4Address\":\"127.0.0.13\",\"port\":7777}]}]}]}";
    /* the validityPeriod of a SearchResult is the time that it can be cached, and 0 is one that cannot (TS 29.510 table 6.2.6.2.2-1) */
    static const char zero_validity[] = "{\"validityPeriod\":0,\"nfInstances\":[]}";
    static const char *contents[] = {NULL, "", "not json", "{}", "[]", no_pcf, other_version, zero_validity};
    size_t i;

    for (i = 0; i < sizeof(contents) / sizeof(contents[0]); i++) {
        bdt_nrf_args_t args;

        args.tc = tc;
        args.content = contents[i];
        ABTS_INT_EQUAL(tc, 0, in_child(bdt_nrf_in_child, &args));
    }
}
