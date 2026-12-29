/*
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2025 British Broadcasting Corporation
 * Author(s): David Waring <david.waring2@bbc.co.uk>
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#include "nmbsmf-mbs-session-handle.c"

/* Link seam, not behaviour under test. The response handlers above reach the session lifecycle and
 * the status-subscription machinery, which this harness does not build: nmbsmf-builders.c carries
 * its own definitions of the session helpers rather than compiling mbs-session.c. Only the Update
 * response handler is exercised; of these, only its two result callbacks are on its path. */
void _mbs_session_do_deleted_callback(_priv_mbs_session_t *sess)
{
    (void)sess;
}

/* Counted, so a test can tell which outcome an Update response was reported as. */
int ut_updated_callbacks = 0;
int ut_update_error_callbacks = 0;
const OpenAPI_problem_details_t *ut_update_error_problem = NULL;

void _mbs_session_do_updated_callback(_priv_mbs_session_t *sess)
{
    (void)sess;
    ut_updated_callbacks++;
}

void _mbs_session_do_update_error_callback(_priv_mbs_session_t *sess, const OpenAPI_problem_details_t *problem_details)
{
    (void)sess;
    ut_update_error_callbacks++;
    ut_update_error_problem = problem_details;
}

bool _context_remove_mbs_session(_priv_mbs_session_t *sess)
{
    (void)sess;
    return true;
}

_priv_mbs_status_subscription_t *_mbs_session_find_subscription(const _priv_mbs_session_t *sess,
                                                                const char *correlation_id)
{
    (void)sess;
    (void)correlation_id;
    return NULL;
}

_priv_mbs_status_subscription_t *_mbs_session_find_active_subscription(const _priv_mbs_session_t *sess, const char *id)
{
    (void)sess;
    (void)id;
    return NULL;
}

OpenAPI_status_subscribe_rsp_data_t *OpenAPI_status_subscribe_rsp_data_parseFromJSON(cJSON *json)
{
    (void)json;
    return NULL;
}

/*
 * The AF receives the StatusNotify of the MB-SMF on its callback URI and has to answer 204.
 * Basis: TS 29.532 V19.3.0 clause 6.2.5.2.3.1 Table 6.2.5.2.3.1-2.
 */
#include <string.h>

#include "unit-test.h"

static bool test_status_notify_is_answered_with_204_no_content(unit_test_ctx *ctx)
{
    /* TS 29.532 V19.3.0 Table 6.2.5.2.3.1-2: "n/a |  |  | 204 No Content | Successful response" */
    ogs_sbi_message_t message;
    memset(&message, 0, sizeof(message));

    ogs_sbi_response_t *response = _nmbsmf_mbs_session_status_notify_response(&message);

    UT_PTR_NOT_NULL(response);
    UT_INT_EQUAL(response->status, OGS_SBI_HTTP_STATUS_NO_CONTENT);
    ogs_sbi_response_free(response);
    return true;
}

static const unit_test_t test_status_notify_204_desc = {
    .name = "nmbsmf-mbssession: a StatusNotify is answered with 204 No Content",
    .fn = test_status_notify_is_answered_with_204_no_content
};

__attribute__ ((constructor))
static void _init_status_notify_tests()
{
    register_unit_test(&test_status_notify_204_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
