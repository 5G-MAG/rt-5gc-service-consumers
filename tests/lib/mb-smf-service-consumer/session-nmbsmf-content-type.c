/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The media type of the Nmbsmf_MBSSession requests that carry a JSON body. It was found by running the MBSF against the MB-SMF
 * of Open5GS: the MB-SMF refused the request with 415 because the HTTP client had sent a POST body as
 * application/x-www-form-urlencoded.
 * Basis: 3GPP TS 29.532 V19.3.0, clause 6.2.2.2.2.
 * Baseline: TS 29.532 V19.3.0
 */
#include <stdbool.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/mbs_session_event_report.h"

#include "context.h"
#include "priv_mbs-session.h"
#include "priv_mbs-status-subscription.h"
#include "priv_tmgi.h"
#include "ssm-addr.h"
#include "nmbsmf-mbs-session-build.h"
#include "nmbsmf-mbs-session-handle.h"

#include "real-session-seams.h"
#include "unit-test.h"

#include "real-session-seams.h"
#include "unit-test.h"

/* A multicast MBS session of a consumer, identified by an SSM and by a TMGI. */
static _priv_mbs_session_t *__new_session(void)
{
    _priv_mbs_session_t *session = _mbs_session_new();
    _priv_tmgi_t *tmgi = _tmgi_create(NULL, NULL);
    struct in_addr source, dest;

    session->session.service_type = MBS_SERVICE_TYPE_MULTICAST;
    session->session.tmgi_req = false;
    inet_pton(AF_INET, "10.0.0.1", &source);
    inet_pton(AF_INET, "232.1.1.1", &dest);
    session->session.ssm = ogs_calloc(1, sizeof(*session->session.ssm));
    session->session.ssm->family = AF_INET;
    session->session.ssm->source.ipv4 = source;
    session->session.ssm->dest_mc.ipv4 = dest;
    _tmgi_set_mbs_service_id(tmgi, "00A1B2");
    _tmgi_set_plmn(tmgi, 262, 1);
    session->session.tmgi = _priv_tmgi_to_public(tmgi);
    return session;
}

static void __delete_session(_priv_mbs_session_t *session)
{
    /* the TMGI of this test is the application's: it is not freed with the session */
    if (session->session.tmgi) {
        _tmgi_free(_priv_tmgi_from_public(session->session.tmgi));
        session->session.tmgi = NULL;
        session->session.tmgi_req = false;
    }
    _mbs_session_delete(session);
}

/*
 * The Create request has a JSON body (CreateReqData), so the request says so: without a Content-Type the HTTP client of the
 * consumer sends a POST body as application/x-www-form-urlencoded, and the MB-SMF refuses it with 415.
 * Basis: TS 29.532 V19.3.0 clause 6.2.2.2.2: “The use of the JSON format shall be signalled by the content type "application/json".”
 */
static bool test_d1_create_request_is_signalled_as_json(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    ogs_sbi_request_t *request = _nmbsmf_mbs_session_build_create((void*)session, NULL);
    const char *content_type;

    UT_PTR_NOT_NULL(request);
    UT_PTR_NOT_NULL(request->http.content);
    UT_INT_EQUAL(request->http.content_length, strlen(request->http.content));

    content_type = request->http.headers ? ogs_sbi_header_get(request->http.headers, OGS_SBI_CONTENT_TYPE) : NULL;
    UT_PTR_NOT_NULL(content_type);
    UT_STR_EQUAL(content_type, "application/" "json");

    ogs_sbi_request_free(request);
    __delete_session(session);
    return true;
}

/*
 * The request that subscribes to the status of an MBS session has a JSON body (StatusSubscribeReqData) as well.
 * Basis: TS 29.532 V19.3.0 clause 6.2.2.2.2: “The use of the JSON format shall be signalled by the content type "application/json".”
 */
static bool test_d1_status_subscribe_request_is_signalled_as_json(unit_test_ctx *ctx)
{
    _priv_mbs_session_t *session = __new_session();
    _priv_mbs_status_subscription_t subsc;
    ogs_sbi_request_t *request;
    const char *content_type;

    memset(&subsc, 0, sizeof(subsc));
    subsc.flags = MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS;
    subsc.session = session;

    request = _nmbsmf_mbs_session_build_status_subscription_create((void*)session, &subsc);
    UT_PTR_NOT_NULL(request);
    UT_PTR_NOT_NULL(request->http.content);
    UT_INT_EQUAL(request->http.content_length, strlen(request->http.content));

    content_type = request->http.headers ? ogs_sbi_header_get(request->http.headers, OGS_SBI_CONTENT_TYPE) : NULL;
    UT_PTR_NOT_NULL(content_type);
    UT_STR_EQUAL(content_type, "application/" "json");

    ogs_sbi_request_free(request);
    __delete_session(session);
    return true;
}

static const unit_test_t test_d1_create_request_is_signalled_as_json_desc = {
    .name = "wire: the Create request of an MBS Session says that its body is application/json",
    .fn = test_d1_create_request_is_signalled_as_json
};

static const unit_test_t test_d1_status_subscribe_request_is_signalled_as_json_desc = {
    .name = "wire: the StatusSubscribe request says that its body is application/json",
    .fn = test_d1_status_subscribe_request_is_signalled_as_json
};

__attribute__ ((constructor))
static void _init_session_nmbsmf_content_type_tests()
{
    register_unit_test(&test_d1_create_request_is_signalled_as_json_desc);
    register_unit_test(&test_d1_status_subscribe_request_is_signalled_as_json_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
