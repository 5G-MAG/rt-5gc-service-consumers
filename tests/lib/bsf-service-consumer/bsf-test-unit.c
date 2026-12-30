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
#include "bsf-service-consumer.h"
#include "bsf-client-sess.h"
#include "bsf-configuration.h"
#include "context.h"
#include "nbsf-management-build.h"
#include "nbsf-process.h"
#include "utils.h"

/* Unit test includes */
#include "bsf-test-unit.h"

/*
 * The requests that the library builds and the answers that it reads, checked against TS 29.521 V19.7.0 without a core network: a request is built and
 * read, an answer is made up and handed to bsf_process_event().
 */

static void cache_narrowed_func(abts_case *tc, void *data);
static void result_status_func(abts_case *tc, void *data);
static void ipv6_request_func(abts_case *tc, void *data);
static void expiry_func(abts_case *tc, void *data);
static void no_client_func(abts_case *tc, void *data);
static void no_nrf_func(abts_case *tc, void *data);
static void empty_ok_func(abts_case *tc, void *data);
static void date_func(abts_case *tc, void *data);
static void time_string_func(abts_case *tc, void *data);
static void nrf_empty_func(abts_case *tc, void *data);
static void configuration_clear_func(abts_case *tc, void *data);
static void nrf_validity_func(abts_case *tc, void *data);

int bsf_unit_initialise(void)
{
    int rv;

    rv = ogs_app_parse_local_conf("af");
    if (rv != OGS_OK) return rv;

    ogs_sbi_context_init(OpenAPI_nf_type_AF);

    /* the context of the library is made by reading the configuration, which here has no section for it: the context is what the tests need */
    (void)_bsf_parse_config("bsf-unit-test");
    return _bsf_client_self() ? OGS_OK : OGS_ERROR;
}

void bsf_unit_terminate(void)
{
    bsf_terminate();
    ogs_sbi_context_final();
}

abts_suite *test_bsf_unit(abts_suite *suite)
{
    suite = ADD_SUITE(suite)

    abts_run_test(suite, cache_narrowed_func, NULL);
    abts_run_test(suite, result_status_func, NULL);
    abts_run_test(suite, ipv6_request_func, NULL);
    abts_run_test(suite, expiry_func, NULL);
    abts_run_test(suite, no_client_func, NULL);
    abts_run_test(suite, no_nrf_func, NULL);
    abts_run_test(suite, empty_ok_func, NULL);
    abts_run_test(suite, date_func, NULL);
    abts_run_test(suite, time_string_func, NULL);
    abts_run_test(suite, nrf_empty_func, NULL);
    abts_run_test(suite, configuration_clear_func, NULL);
    abts_run_test(suite, nrf_validity_func, NULL);

    return suite;
}

typedef struct outcome_s {
    int calls;
    int http_status;
    bool binding;
    char dnn[32];
    char cause[64];
} outcome_t;

static bool result_callback(const bsf_pcf_binding_result_t *result, void *user_data)
{
    outcome_t *outcome = user_data;

    outcome->calls++;
    outcome->http_status = result->http_status;
    outcome->binding = result->pcf_binding != NULL;
    snprintf(outcome->dnn, sizeof(outcome->dnn), "%s", result->pcf_binding && result->pcf_binding->dnn ? result->pcf_binding->dnn : "");
    snprintf(outcome->cause, sizeof(outcome->cause), "%s", result->problem_cause ? result->problem_cause : "");
    return true;
}

/* A request for the PCF binding of the UE address, as bsf_retrieve_pcf_binding_with_result() makes it, waiting for the answer of the BSF */
static ogs_sbi_xact_t *request_new(abts_case *tc, ogs_sockaddr_t *ue_address, const bsf_pcf_binding_query_t *query, outcome_t *outcome)
{
    bsf_client_sess_t *sess = _bsf_client_sess_new();
    ogs_sbi_xact_t *xact;

    ABTS_PTR_NOTNULL(tc, sess);
    _bsf_client_sess_ue_address_set(sess, ue_address);
    if (ue_address->ogs_sa_family == AF_INET)
        _bsf_client_sess_ipv4addr_set_from_sockaddr(sess, ue_address);
    else
        _bsf_client_sess_ipv6prefix_set_from_sockaddr(sess, ue_address);
    if (query) _bsf_client_sess_query_set(sess, query);
    _bsf_client_sess_result_callback_set(sess, result_callback, outcome);
    xact = ogs_sbi_xact_add(OGS_INVALID_POOL_ID, &sess->sbi, OpenAPI_service_name_nbsf_management, NULL,
                            (ogs_sbi_build_f)_nbsf_management_pcf_binding_build, sess, NULL);
    ABTS_PTR_NOTNULL(tc, xact);
    return xact;
}

/* The answer of the BSF to the request, as the client of the library hands it over; the request and its session are released by it */
static void answer_cached(abts_case *tc, ogs_sbi_xact_t *xact, int status, const char *content, const char *cache_control)
{
    ogs_event_t *e = ogs_event_new(OGS_EVENT_SBI_CLIENT);
    ogs_sbi_response_t *response = ogs_sbi_response_new();

    ogs_assert(e && response);
    response->status = status;
    response->h.method = ogs_strdup(OGS_SBI_HTTP_METHOD_GET);
    response->h.uri = ogs_strdup("http://127.0.0.14:7777/nbsf-management/v1/pcfBindings");
    if (content) {
        response->http.content = ogs_strdup(content);
        response->http.content_length = strlen(content);
        ogs_sbi_header_set(response->http.headers, OGS_SBI_CONTENT_TYPE, status >= 300 ? OGS_SBI_CONTENT_PROBLEM_TYPE : OGS_SBI_CONTENT_JSON_TYPE);
    }
    if (cache_control) ogs_sbi_header_set(response->http.headers, "Cache-Control", cache_control);
    e->sbi.response = response;
    e->sbi.data = OGS_UINT_TO_POINTER(xact->id);
    e->sbi.state = OGS_OK;
    ABTS_TRUE(tc, bsf_process_event(e));
    ogs_event_free(e);
}

static void answer(abts_case *tc, ogs_sbi_xact_t *xact, int status, const char *content)
{
    answer_cached(tc, xact, status, content, NULL);
}

#define BINDING "{\"dnn\":\"internet\",\"snssai\":{\"sst\":1},\"ipv4Addr\":\"10.45.0.2\",\"pcfFqdn\":\"pcf.example.net\"}"

/*
 * The cache of the library is keyed by the UE address. An answer to a query with the narrowing keys (DNN, slice, SUPI, GPSI, IP domain) is the one of
 * that combination, so it is not kept under the bare address, where it would answer a plain query for the same address in another slice or domain
 * (CONSUMERS audit O16).
 */
static void cache_narrowed_func(abts_case *tc, void *data)
{
    ogs_sockaddr_t *ue = NULL;
    outcome_t outcome;
    bsf_pcf_binding_query_t query;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue, AF_UNSPEC, "10.45.0.2", 0, 0));

    memset(&outcome, 0, sizeof(outcome));
    memset(&query, 0, sizeof(query));
    query.dnn = "internet";
    answer_cached(tc, request_new(tc, ue, &query, &outcome), 200, BINDING, "max-age=60");
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_INT_EQUAL(tc, 200, outcome.http_status);
    ABTS_TRUE(tc, outcome.binding);
    ABTS_TRUE(tc, _bsf_client_pcf_bindings_from_cache(ue) == NULL);

    /* a query with an empty query structure is a plain one */
    memset(&outcome, 0, sizeof(outcome));
    memset(&query, 0, sizeof(query));
    answer_cached(tc, request_new(tc, ue, &query, &outcome), 200, BINDING, "max-age=60");
    ABTS_TRUE(tc, outcome.binding);
    ABTS_TRUE(tc, _bsf_client_pcf_bindings_from_cache(ue) != NULL);

    /* and it is then answered from the cache, at once */
    memset(&outcome, 0, sizeof(outcome));
    ABTS_TRUE(tc, bsf_retrieve_pcf_binding_with_result(ue, NULL, result_callback, &outcome));
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_INT_EQUAL(tc, 200, outcome.http_status);
    ABTS_STR_EQUAL(tc, "internet", outcome.dnn);

    ogs_freeaddrinfo(ue);
}

/*
 * TS 29.521 V19.7.0 table 5.3.2.3.2-3: the answers to the query are 200 with the binding, 204 or 404 without, 400 with the cause
 * (MULTIPLE_BINDING_INFO_FOUND, MANDATORY_QUERY_PARAM_MISSING) and the 307 and 308 redirections (CONSUMERS audit O15): the requester is told which
 */
static void result_status_func(abts_case *tc, void *data)
{
    static const struct {
        int status;
        const char *content;
        const char *cause;
    } cases[] = {
        {204, NULL, ""},
        {404, "{\"title\":\"Not Found\",\"status\":404,\"cause\":\"DATA_NOT_FOUND\"}", "DATA_NOT_FOUND"},
        {400, "{\"title\":\"Bad Request\",\"status\":400,\"cause\":\"MULTIPLE_BINDING_INFO_FOUND\"}", "MULTIPLE_BINDING_INFO_FOUND"},
        {400, "{\"title\":\"Bad Request\",\"status\":400,\"cause\":\"MANDATORY_QUERY_PARAM_MISSING\"}", "MANDATORY_QUERY_PARAM_MISSING"},
        {307, NULL, ""},
        {308, NULL, ""},
        {500, "not a ProblemDetails", ""},
    };
    ogs_sockaddr_t *ue = NULL;
    int i;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue, AF_UNSPEC, "10.45.0.3", 0, 0));
    for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        outcome_t outcome;

        memset(&outcome, 0, sizeof(outcome));
        answer(tc, request_new(tc, ue, NULL, &outcome), cases[i].status, cases[i].content);
        ABTS_INT_EQUAL(tc, 1, outcome.calls);
        ABTS_INT_EQUAL(tc, cases[i].status, outcome.http_status);
        ABTS_TRUE(tc, !outcome.binding);
        ABTS_STR_EQUAL(tc, cases[i].cause, outcome.cause);
    }
    ogs_freeaddrinfo(ue);
}

/*
 * TS 29.521 V19.7.0 clause 4.2.4.2: the IPv6 address of the UE "shall be formatted as an IPv6 prefix value including the trailing prefix length /128",
 * and one and only one of ipv4Addr, ipv6Prefix and macAddr48 is present
 */
static void ipv6_request_func(abts_case *tc, void *data)
{
    ogs_sockaddr_t *ue = NULL;
    outcome_t outcome;
    ogs_sbi_xact_t *xact;
    bsf_client_sess_t *sess;
    ogs_sbi_request_t *request;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue, AF_UNSPEC, "2001:db8:cafe::2", 0, 0));
    memset(&outcome, 0, sizeof(outcome));
    xact = request_new(tc, ue, NULL, &outcome);
    sess = ogs_container_of(xact->sbi_object, bsf_client_sess_t, sbi);
    request = _nbsf_management_pcf_binding_build(sess, NULL);
    ABTS_PTR_NOTNULL(tc, request);
    if (request) {
        const char *prefix = ogs_hash_get(request->http.params, OGS_SBI_PARAM_IPV6PREFIX, OGS_HASH_KEY_STRING);

        ABTS_STR_EQUAL(tc, "2001:db8:cafe::2/128", prefix ? prefix : "(none)");
        ABTS_TRUE(tc, ogs_hash_get(request->http.params, OGS_SBI_PARAM_IPV4ADDR, OGS_HASH_KEY_STRING) == NULL);
        ogs_sbi_request_free(request);
    }
    answer(tc, xact, 204, NULL);
    ogs_freeaddrinfo(ue);
}

/*
 * TS 29.500 V19.7.1 clause 5.2.2.2: the cache directives no-cache, no-store and max-age "shall be supported"; max-age is in seconds, minus the Age of
 * the answer; an answer without directives is not kept (CONSUMERS audit R7)
 */
static void expiry_func(abts_case *tc, void *data)
{
    static const struct {
        const char *cache_control, *age;
        int seconds;
    } cases[] = {
        {"max-age=60", NULL, 60},
        {"max-age=60", "20", 40},
        {"max-age=60", "90", 0},
        {"no-cache", NULL, 0},
        {"no-store, max-age=60", NULL, 0},
        {"public, max-age=10", NULL, 10},
        {NULL, NULL, 0},
    };
    int i;

    for (i = 0; i < (int)(sizeof(cases) / sizeof(cases[0])); i++) {
        ogs_sbi_response_t *response = ogs_sbi_response_new();
        ogs_time_t before, expiry, after;

        if (cases[i].cache_control) ogs_sbi_header_set(response->http.headers, "Cache-Control", cases[i].cache_control);
        if (cases[i].age) ogs_sbi_header_set(response->http.headers, "Age", cases[i].age);
        before = ogs_time_now();
        expiry = _response_to_expiry_time(response);
        after = ogs_time_now();
        ABTS_TRUE(tc, expiry >= before + ogs_time_from_sec(cases[i].seconds));
        ABTS_TRUE(tc, expiry <= after + ogs_time_from_sec(cases[i].seconds));
        ogs_sbi_response_free(response);
    }
}

/* The answer of the NRF to the discovery of a BSF, as the client of the library hands it over */
static void nrf_answer(abts_case *tc, ogs_sbi_xact_t *xact, const char *content)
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
    ABTS_TRUE(tc, bsf_process_event(e));
    ogs_event_free(e);
}

/*
 * The callback is called exactly once for each request (the header of the library): also when the NRF has found a BSF that the request cannot be sent
 * to, here one that offers the service only with another version in the URI (TS 29.510 table 6.1.6.2.3-1, versions), which the client of the
 * request is looked up by. The request is released with its session.
 */
static void no_client_func(abts_case *tc, void *data)
{
    static const char *search_result = "{\"validityPeriod\":100,\"nfInstances\":[{\"nfInstanceId\":\"11111111-1111-4111-8111-111111111111\","
        "\"nfType\":\"BSF\",\"nfStatus\":\"REGISTERED\",\"ipv4Addresses\":[\"127.0.0.14\"],\"nfServices\":[{\"serviceInstanceId\":\"1\","
        "\"serviceName\":\"nbsf-management\",\"versions\":[{\"apiVersionInUri\":\"v2\",\"apiFullVersion\":\"2.0.0\"}],\"scheme\":\"http\","
        "\"nfServiceStatus\":\"REGISTERED\",\"ipEndPoints\":[{\"ipv4Address\":\"127.0.0.14\",\"port\":7777}]}]}]}";
    ogs_sockaddr_t *ue = NULL;
    outcome_t outcome;
    ogs_sbi_xact_t *xact;
    bsf_client_sess_t *sess;

    /* the clients of the NFs that the NRF names are plain HTTP here (the configuration of an NF sets this) */
    ogs_sbi_self()->tls.client.scheme = OpenAPI_uri_scheme_http;
    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue, AF_UNSPEC, "10.45.0.4", 0, 0));
    memset(&outcome, 0, sizeof(outcome));
    xact = request_new(tc, ue, NULL, &outcome);
    sess = ogs_container_of(xact->sbi_object, bsf_client_sess_t, sbi);
    nrf_answer(tc, xact, search_result);
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_INT_EQUAL(tc, 0, outcome.http_status);
    ABTS_TRUE(tc, !outcome.binding);
    ABTS_TRUE(tc, !_bsf_client_context_active_sessions_exists(sess));
    if (_bsf_client_context_active_sessions_exists(sess)) _bsf_client_sess_free(sess);
    /* the BSF of the answer is not kept for the tests that follow */
    {
        ogs_sbi_nf_instance_t *nf_instance = ogs_sbi_nf_instance_find("11111111-1111-4111-8111-111111111111");

        if (nf_instance) ogs_sbi_nf_instance_remove(nf_instance);
    }
    ogs_freeaddrinfo(ue);
}

/*
 * The same when the request cannot be sent at all: here no NRF is configured and no BSF is known, so the discovery of the BSF fails when the library
 * takes up the request (the event that bsf_retrieve_pcf_binding_with_result() queues). The callback is called once, with no answer (status 0), and
 * the request is released.
 */
static void no_nrf_func(abts_case *tc, void *data)
{
    ogs_sockaddr_t *ue = NULL;
    outcome_t outcome;
    ogs_event_t *e = NULL;
    int events = 0;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue, AF_UNSPEC, "10.45.0.5", 0, 0));
    memset(&outcome, 0, sizeof(outcome));
    ABTS_TRUE(tc, bsf_retrieve_pcf_binding_with_result(ue, NULL, result_callback, &outcome));
    ABTS_INT_EQUAL(tc, 0, outcome.calls);
    while (OGS_OK == ogs_queue_trypop(ogs_app()->queue, (void **)&e)) {
        ABTS_TRUE(tc, bsf_process_event(e));
        ogs_event_free(e);
        events++;
    }
    ABTS_INT_EQUAL(tc, 1, events);
    ABTS_INT_EQUAL(tc, 1, outcome.calls);
    ABTS_INT_EQUAL(tc, 0, outcome.http_status);
    ABTS_TRUE(tc, !outcome.binding);
    ABTS_INT_EQUAL(tc, 0, (int)ogs_list_count(&_bsf_client_self()->active_sessions_list));
    ogs_freeaddrinfo(ue);
}

/*
 * TS 29.521 clause 4.2.4.2: the 200 carries the PcfBinding. An answer of 200 that has none (or has one that cannot be read) is not an answer
 * that the requester can use, so it is reported as the answers that cannot be used are (status 0, no binding, as the header says), and it is not
 * kept in the cache.
 */
static void empty_ok_func(abts_case *tc, void *data)
{
    static const char *contents[] = {NULL, "", "not json", "{}", "{\"dnn\":\"internet\"}"};
    ogs_sockaddr_t *ue = NULL;
    size_t i;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue, AF_UNSPEC, "10.45.0.6", 0, 0));
    for (i = 0; i < sizeof(contents) / sizeof(contents[0]); i++) {
        outcome_t outcome;

        memset(&outcome, 0, sizeof(outcome));
        answer_cached(tc, request_new(tc, ue, NULL, &outcome), 200, contents[i], "max-age=60");
        ABTS_INT_EQUAL(tc, 1, outcome.calls);
        ABTS_INT_EQUAL(tc, 0, outcome.http_status);
        ABTS_TRUE(tc, !outcome.binding);
        ABTS_TRUE(tc, _bsf_client_pcf_bindings_from_cache(ue) == NULL);
    }
    ogs_freeaddrinfo(ue);
}

/*
 * The same for the answer of the NRF to the discovery: a 200 that has no SearchResult that can be read is not one that a BSF can be taken from, and the
 * request ends as one whose BSF cannot be found.
 */
static void nrf_empty_func(abts_case *tc, void *data)
{
    static const char *contents[] = {NULL, "", "not json", "{}"};
    ogs_sockaddr_t *ue = NULL;
    size_t i;

    ogs_assert(OGS_OK == ogs_getaddrinfo(&ue, AF_UNSPEC, "10.45.0.7", 0, 0));
    for (i = 0; i < sizeof(contents) / sizeof(contents[0]); i++) {
        outcome_t outcome;
        ogs_sbi_xact_t *xact;
        bsf_client_sess_t *sess;

        memset(&outcome, 0, sizeof(outcome));
        xact = request_new(tc, ue, NULL, &outcome);
        sess = ogs_container_of(xact->sbi_object, bsf_client_sess_t, sbi);
        nrf_answer(tc, xact, contents[i]);
        ABTS_INT_EQUAL(tc, 1, outcome.calls);
        ABTS_INT_EQUAL(tc, 0, outcome.http_status);
        ABTS_TRUE(tc, !outcome.binding);
        ABTS_TRUE(tc, !_bsf_client_context_active_sessions_exists(sess));
        if (_bsf_client_context_active_sessions_exists(sess)) _bsf_client_sess_free(sess);
    }
    ogs_freeaddrinfo(ue);
}

/* Fills the stack below the caller with bytes that are not zero, so that what a function leaves unset in its frame is not by chance zero */
static void __attribute__((noinline)) dirty_stack(void)
{
    volatile char filler[8192];
    size_t i;

    for (i = 0; i < sizeof(filler); i++) filler[i] = (char)0x01;
}

/*
 * The Date header of an answer is the time that its lifetime counts from (RFC 9111 clause 4.2.3); one that cannot be read is no Date, and the lifetime
 * counts from the time of the answer, as it does without the header. The expiry was computed from a time structure that nothing had set.
 */
static void date_func(abts_case *tc, void *data)
{
    static const char *dates[] = {"not a date", "", "Sunday, 06-Nov-94 08:49:37 GMT", "Sun Nov  6 08:49:37 1994", "Sun, 06 Nov 1994"};
    size_t i;

    /* a Date that can be read, 100 seconds before the answer arrived: the lifetime counts from it (the Date has whole seconds) */
    {
        ogs_sbi_response_t *response = ogs_sbi_response_new();
        ogs_time_t before, expiry, after;
        struct tm gmt;
        char date[48];

        before = ogs_time_now();
        ogs_gmtime(ogs_time_sec(before) - 100, &gmt);
        ogs_strftime(date, sizeof(date), "%a, %d %b %Y %H:%M:%S GMT", &gmt);
        ogs_sbi_header_set(response->http.headers, "Cache-Control", "max-age=60");
        ogs_sbi_header_set(response->http.headers, "Date", date);
        dirty_stack();
        expiry = _response_to_expiry_time(response);
        after = ogs_time_now();
        ABTS_TRUE(tc, expiry >= before - ogs_time_from_sec(41));
        ABTS_TRUE(tc, expiry <= after - ogs_time_from_sec(40));
        ogs_sbi_response_free(response);
    }

    for (i = 0; i < sizeof(dates) / sizeof(dates[0]); i++) {
        ogs_sbi_response_t *response = ogs_sbi_response_new();
        ogs_time_t before, expiry, after;

        ogs_sbi_header_set(response->http.headers, "Cache-Control", "max-age=60");
        ogs_sbi_header_set(response->http.headers, "Date", dates[i]);
        before = ogs_time_now();
        dirty_stack();
        expiry = _response_to_expiry_time(response);
        after = ogs_time_now();
        ABTS_TRUE(tc, expiry >= before + ogs_time_from_sec(60));
        ABTS_TRUE(tc, expiry <= after + ogs_time_from_sec(60));
        ogs_sbi_response_free(response);
    }
}

/* The text of a time in the debug output of the cache of bindings: the time is in microseconds, and its text was made from it as if it were seconds */
static void time_string_func(abts_case *tc, void *data)
{
    char *text = _time_string(ogs_time_from_sec(1798618351)); /* Wed Dec 30 08:12:31 2026 UTC */

    ABTS_PTR_NOTNULL(tc, text);
    if (text) {
        ABTS_TRUE(tc, strstr(text, "2026") != NULL);
        ABTS_TRUE(tc, strstr(text, "08:12:31") != NULL);
        ogs_free(text);
    }
}

/*
 * Clearing the configuration empties both lists: the addresses of the BSF servers are released with their own list, and the addresses of the
 * notification listeners with theirs (neither list keeps the head of nodes that were released).
 */
static void configuration_clear_func(abts_case *tc, void *data)
{
    bsf_configuration_t config;

    _bsf_configuration_init(&config);
    ABTS_INT_EQUAL(tc, OGS_OK, _bsf_configuration_notification_listeners_add(&config, "127.0.0.1", 7000));
    ABTS_INT_EQUAL(tc, OGS_OK, _bsf_configuration_server_add(&config, "127.0.0.2", 7001));
    ABTS_INT_EQUAL(tc, OGS_OK, _bsf_configuration_server_add(&config, "127.0.0.3", 7002));
    ABTS_TRUE(tc, _bsf_configuration_notification_listeners_exist(&config));
    ABTS_TRUE(tc, _bsf_configuration_servers_exist(&config));

    _bsf_configuration_clear(&config);

    ABTS_TRUE(tc, !_bsf_configuration_notification_listeners_exist(&config));
    ABTS_TRUE(tc, !_bsf_configuration_servers_exist(&config));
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

typedef struct nrf_args_s {
    abts_case *tc;
    const char *content;
} nrf_args_t;

/* One request that waits for the answer of the NRF, which has the content that is given: 0 if the requester was told once that there is no binding */
static int nrf_in_child(void *arg)
{
    const nrf_args_t *args = arg;
    ogs_sockaddr_t *ue = NULL;
    outcome_t outcome;
    ogs_sbi_xact_t *xact;

    if (OGS_OK != ogs_getaddrinfo(&ue, AF_UNSPEC, "10.45.0.8", 0, 0)) return 10;
    memset(&outcome, 0, sizeof(outcome));
    xact = request_new(args->tc, ue, NULL, &outcome);
    if (!xact) return 11;
    nrf_answer(args->tc, xact, args->content);
    return (outcome.calls == 1 && outcome.http_status == 0 && !outcome.binding) ? 0 : 12;
}

/*
 * The validityPeriod of a SearchResult is the time in seconds that the result can be cached (TS 29.510 table 6.2.6.2.2-1) and nothing in the text
 * keeps it from being 0: a result that cannot be cached still names the NFs that match. An answer of the NRF with that value is handled as any other
 * (here, with no BSF in it: the request ends as one whose BSF cannot be found).
 */
static void nrf_validity_func(abts_case *tc, void *data)
{
    static const char *contents[] = {"{\"validityPeriod\":0,\"nfInstances\":[]}", "{\"validityPeriod\":1,\"nfInstances\":[]}"};
    size_t i;

    for (i = 0; i < sizeof(contents) / sizeof(contents[0]); i++) {
        nrf_args_t args;

        args.tc = tc;
        args.content = contents[i];
        ABTS_INT_EQUAL(tc, 0, in_child(nrf_in_child, &args));
    }
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
