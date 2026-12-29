#ifndef _MB_SMF_SC_PRIV_MBS_CONTEXT_H_
#define _MB_SMF_SC_PRIV_MBS_CONTEXT_H_
/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "mbs-context.h"
#include "ref_count_sbi_object.h"

#ifdef __cplusplus
extern "C" {
#endif

/* What is known of one request of a kind that has been sent, and not been answered yet */
typedef struct _priv_mbs_context_pending_s {
    bool waiting;
    void *callback;
    void *callback_data;
} _priv_mbs_context_pending_t;

typedef struct _priv_mbs_context_s {
    ogs_lnode_t node;                 /* to keep the contexts in a list */

    _ref_count_sbi_object_t *sbi_object; /* the MB-SMF found for this context lives here */
    bool discovered;                  /* an answer came from the MB-SMF, so the following requests need no discovery */

    OpenAPI_mbs_session_id_t *mbs_session_id;
    bool has_area_session_id;
    uint16_t area_session_id;

    /* The subscription */
    char *subscription_id;            /* the last segment of the Location of the created subscription */
    char *correlation_id;             /* notifyCorrelationId, unique among the contexts, so that notifications find us */
    char *notify_uri;
    uint32_t events;
    uint32_t one_time_events;
    uint32_t immediate_report_events;
    time_t expiry_time;               /* 0 if none */
    char *subscription_routing_binding; /* 3gpp-Sbi-Routing-Binding value of the Binding Indication of the MB-SMF for the subscription, NULL for none */
    mb_smf_sc_mbs_context_notify_cb notify_callback;
    void *notify_callback_data;

    /* Requests waiting for an answer, one of each kind */
    _priv_mbs_context_pending_t update;
    _priv_mbs_context_pending_t subscribe;
    _priv_mbs_context_pending_t modify;
    _priv_mbs_context_pending_t unsubscribe;
} _priv_mbs_context_t;

/* What a request of the builders carries beyond the context */
typedef struct _priv_mbs_context_update_params_s {
    mb_smf_sc_mbs_context_action_t action;
    uint32_t dl_teid;
    const struct in_addr *dl_ipv4;
    const struct in6_addr *dl_ipv6;
} _priv_mbs_context_update_params_t;

typedef struct _priv_mbs_context_modify_params_s {
    uint32_t events;
    uint32_t one_time_events;
    time_t expiry_time;
    const char *notify_uri;
} _priv_mbs_context_modify_params_t;

static inline mb_smf_sc_mbs_context_t *_priv_mbs_context_to_public(_priv_mbs_context_t *context)
{
    return (mb_smf_sc_mbs_context_t*)context;
}

static inline _priv_mbs_context_t *_priv_mbs_context_from_public(mb_smf_sc_mbs_context_t *context)
{
    return (_priv_mbs_context_t*)context;
}

/* The context that an SBI object belongs to, NULL if it is not the object of a context */
_priv_mbs_context_t *_mbs_context_from_sbi_object(const ogs_sbi_object_t *sbi_object);
/* The context with this notifyCorrelationId, NULL if there is none */
_priv_mbs_context_t *_mbs_context_find_by_correlation_id(const char *correlation_id);
/* Take the contexts that are left away: part of the termination of the library */
void _mbs_context_free_all(void);

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

#endif /* _MB_SMF_SC_PRIV_MBS_CONTEXT_H_ */
