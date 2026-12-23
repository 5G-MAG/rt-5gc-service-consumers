#ifndef _MB_SMF_SC_NMBSMF_MBS_CONTEXT_HANDLE_H_
#define _MB_SMF_SC_NMBSMF_MBS_CONTEXT_HANDLE_H_
/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#include "ogs-sbi.h"

#include "priv_mbs-context.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Answers of the MB-SMF to the requests of a context: each runs the callback of the request that was waiting for it.
 * A NULL response is a request that nobody answered (a timeout). */
void _nmbsmf_mbs_context_update_response(_priv_mbs_context_t *context, ogs_sbi_response_t *response);
void _nmbsmf_mbs_context_subscribe_response(_priv_mbs_context_t *context, ogs_sbi_response_t *response);
void _nmbsmf_mbs_context_modify_response(_priv_mbs_context_t *context, ogs_sbi_response_t *response);
void _nmbsmf_mbs_context_unsubscribe_response(_priv_mbs_context_t *context, ogs_sbi_response_t *response);

/* The answer to the request, whichever kind of request it is (a NULL response is no answer in time) */
void _nmbsmf_mbs_context_answer(_priv_mbs_context_t *context, const ogs_sbi_request_t *request, ogs_sbi_response_t *response);

/* The request could not go to an MB-SMF (discovery found none): the callback of the request in the answer's place */
void _nmbsmf_mbs_context_request_failed(_priv_mbs_context_t *context, const ogs_sbi_request_t *request);
/* The request that went out was not answered in time */
void _nmbsmf_mbs_context_request_timed_out(_priv_mbs_context_t *context, const ogs_sbi_request_t *request);

/* A ContextStatusNotify request: the events go to the callback of the subscription, the response is for the MB-SMF */
ogs_sbi_response_t *_nmbsmf_mbs_context_notify(const ogs_sbi_request_t *request);

/* Which kind of request a request of a context is: update, subscribe, modify or unsubscribe; NULL if it is none of them */
_priv_mbs_context_pending_t *_nmbsmf_mbs_context_pending_for_request(_priv_mbs_context_t *context,
                                                                     const ogs_sbi_request_t *request);

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

#endif /* _MB_SMF_SC_NMBSMF_MBS_CONTEXT_HANDLE_H_ */
