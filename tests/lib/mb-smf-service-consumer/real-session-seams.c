/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The seams of mb-smf-sc-session-tests: the context of the library, the status subscriptions and the sending of a
 * request are replaced, so that the sources of the MBS Session, its response handlers and its builders can be run
 * as they are. Nothing here is behaviour under test.
 */
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "context.h"
#include "priv_mbs-session.h"
#include "priv_mbs-status-subscription.h"
#include "priv_tmgi.h"

#include "real-session-seams.h"

/* context.c: the sessions and TMGIs the library knows of */
static OGS_LIST(__sessions);
static OGS_LIST(__tmgis);

bool _context_add_mbs_session(_priv_mbs_session_t *session)
{
    if (!session) return false;
    ogs_list_add(&__sessions, session);
    return true;
}

bool _context_remove_mbs_session(_priv_mbs_session_t *session)
{
    if (!session) return false;
    ogs_list_remove(&__sessions, session);
    _mbs_session_delete(session);
    return true;
}

ogs_list_t *_context_mbs_sessions()
{
    return &__sessions;
}

bool _context_add_tmgi(_priv_tmgi_t *tmgi)
{
    if (!tmgi) return false;
    ogs_list_add(&__tmgis, _priv_tmgi_to_private_lnode(tmgi));
    return true;
}

bool _context_remove_tmgi(_priv_tmgi_t *tmgi)
{
    if (!tmgi) return false;
    ogs_list_remove(&__tmgis, _priv_tmgi_to_private_lnode(tmgi));
    return true;
}

const ogs_list_t *_context_tmgis()
{
    return &__tmgis;
}

/* The status subscriptions of the sessions of these tests have no notification server of their own. */
const ogs_sockaddr_t *_context_get_notification_address()
{
    return NULL;
}

/* mbs-status-subscription.c: not under test here, the sessions of these tests have none */
void _mbs_status_subscription_delete(_priv_mbs_status_subscription_t *subsc)
{
    (void)subsc;
}

void _mbs_status_subscription_send_create(_priv_mbs_status_subscription_t *subsc)
{
    (void)subsc;
}

void _mbs_status_subscription_send_update(_priv_mbs_status_subscription_t *subsc)
{
    (void)subsc;
}

void _mbs_status_subscription_send_delete(_priv_mbs_status_subscription_t *subsc)
{
    (void)subsc;
}

/* The SBI transaction: the request is built where the library asks for it, and kept instead of being sent. */
typedef struct ut_sent_entry_s {
    ogs_sbi_request_t *request;
    OpenAPI_service_name_e service_name;
    bool discover_only;
    bool has_tai;
    ogs_5gs_tai_t tai;
} ut_sent_entry_t;

static ut_sent_entry_t __sent[32];
static size_t __num_sent = 0;

ogs_sbi_xact_t *ogs_sbi_xact_add(ogs_pool_id_t sbi_object_id, ogs_sbi_object_t *sbi_object,
                                 OpenAPI_service_name_e service_name, ogs_sbi_discovery_option_t *discovery_option,
                                 ogs_sbi_build_f build, void *context, void *data)
{
    (void)sbi_object_id;
    ogs_sbi_xact_t *xact = ogs_calloc(1, sizeof(*xact));
    xact->sbi_object = sbi_object;
    xact->service_name = service_name;
    xact->discovery_option = discovery_option;
    if (build) xact->request = build(context, data);
    return xact;
}

static int __record(ogs_sbi_xact_t *xact, bool discover_only)
{
    if (__num_sent < sizeof(__sent)/sizeof(__sent[0])) {
        __sent[__num_sent].request = xact->request;
        __sent[__num_sent].service_name = xact->service_name;
        __sent[__num_sent].discover_only = discover_only;
        __sent[__num_sent].has_tai = xact->discovery_option && xact->discovery_option->tai_presence;
        if (__sent[__num_sent].has_tai) __sent[__num_sent].tai = xact->discovery_option->tai;
        __num_sent++;
    } else if (xact->request) {
        ogs_sbi_request_free(xact->request);
    }
    if (xact->discovery_option) ogs_sbi_discovery_option_free(xact->discovery_option);
    ogs_free(xact);
    return OGS_OK;
}

int ogs_sbi_discover_and_send(ogs_sbi_xact_t *xact)
{
    return __record(xact, false);
}

int ogs_sbi_discover_only(ogs_sbi_xact_t *xact)
{
    return __record(xact, true);
}

bool ut_sent_discover_only(size_t n)
{
    return (n < __num_sent) ? __sent[n].discover_only : false;
}

bool ut_sent_discovery_tai(size_t n, ogs_5gs_tai_t *tai)
{
    if (n >= __num_sent || !__sent[n].has_tai) return false;
    if (tai) *tai = __sent[n].tai;
    return true;
}

void ut_sent_clear(void)
{
    size_t i;
    for (i = 0; i < __num_sent; i++) {
        if (__sent[i].request) ogs_sbi_request_free(__sent[i].request);
    }
    memset(__sent, 0, sizeof(__sent));
    __num_sent = 0;
}

size_t ut_sent_count(void)
{
    return __num_sent;
}

const ogs_sbi_request_t *ut_sent_request(size_t n)
{
    return (n < __num_sent) ? __sent[n].request : NULL;
}

OpenAPI_service_name_e ut_sent_service(size_t n)
{
    return (n < __num_sent) ? __sent[n].service_name : OpenAPI_service_name_NULL;
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
