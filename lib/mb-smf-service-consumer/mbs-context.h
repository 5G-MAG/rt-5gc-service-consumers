#ifndef _MB_SMF_MBS_CONTEXT_H_
#define _MB_SMF_MBS_CONTEXT_H_
/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The MBS session context of a multicast MBS session at the MB-SMF, as an NF Service Consumer such as the SMF uses it:
 * ContextUpdate, ContextStatusSubscribe (creation and modification), ContextStatusUnSubscribe and the receiving of
 * ContextStatusNotify.
 * Basis: 3GPP TS 29.532 V19.3.0, clauses 5.3.2.5, 5.3.2.9, 5.3.2.10 and 5.3.2.11.
 */
#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include <netinet/in.h>

#include "ogs-proto.h"
#include "ogs-sbi.h"
#include "openapi/model/context_status_event_report.h"
#include "openapi/model/context_status_subscribe_rsp_data.h"
#include "openapi/model/mbs_session_id.h"
#include "openapi/model/problem_details.h"
#include "openapi/model/ssm.h"

#include "macros.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @defgroup mbs_context_class MBS session contexts of multicast MBS sessions
 * @{
 */

/** The MBS session context of one multicast MBS session (or, for a location dependent one, of one of its areas)
 *
 * Opaque to the application. All the requests of one context go to the MB-SMF that the first of them found.
 * Only one request of each kind (update, subscribe, modify, unsubscribe) can be waiting for its answer at a time.
 */
typedef struct mb_smf_sc_mbs_context_s mb_smf_sc_mbs_context_t;

/** The action of a ContextUpdate (ContextUpdateAction) */
typedef enum mb_smf_sc_mbs_context_action_e {
    MBS_CONTEXT_ACTION_START = 1,     /**< Start MBS data reception */
    MBS_CONTEXT_ACTION_TERMINATE = 2  /**< Terminate MBS data reception */
} mb_smf_sc_mbs_context_action_t;

/** The events of a context status subscription (ContextStatusEventType), to be ORed */
typedef enum mb_smf_sc_mbs_context_event_e {
    MBS_CONTEXT_EVENT_QOS_INFO = 0x01,
    MBS_CONTEXT_EVENT_STATUS_INFO = 0x02,
    MBS_CONTEXT_EVENT_SERVICE_AREA_INFO = 0x04,
    MBS_CONTEXT_EVENT_SESSION_RELEASE = 0x08,
    MBS_CONTEXT_EVENT_MULT_TRANS_ADD_CHANGE = 0x10,
    MBS_CONTEXT_EVENT_SECURITY_INFO = 0x20,
    /** The events that an SMF subscribes to in this release, with continuous reporting */
    MBS_CONTEXT_EVENTS_SMF = 0x3f
} mb_smf_sc_mbs_context_event_t;

/** What the ContextUpdate response of the MB-SMF carries for an SMF that asked to start MBS data reception */
typedef struct mb_smf_sc_mbs_context_update_result_s {
    const OpenAPI_ssm_t *ll_ssm; /**< Low Layer SSM address of the MB-UPF for multicast transport over N19mb, `NULL` if not given */
    bool has_c_teid;             /**< `true` if @a c_teid is set */
    uint32_t c_teid;             /**< Common TEID allocated by the MB-UPF */
} mb_smf_sc_mbs_context_update_result_t;

/** Callback for the result of a ContextUpdate
 *
 * @param context The context the request was sent for.
 * @param result `OGS_DONE` if the MB-SMF accepted the update, `OGS_ETIMEDOUT` if it did not answer, else `OGS_ERROR`.
 * @param update_result What the MB-SMF answered with (a 204 gives an empty result), `NULL` on failure.
 * @param problem_details The ProblemDetails of a failure if there was one, else `NULL`. Valid during the callback only.
 * @param data The pointer given with the request.
 */
typedef void (*mb_smf_sc_mbs_context_update_cb)(mb_smf_sc_mbs_context_t *context, int result,
                                               const mb_smf_sc_mbs_context_update_result_t *update_result,
                                               const OpenAPI_problem_details_t *problem_details, void *data);

/** Callback for the result of a subscription request
 *
 * @param context The context the request was sent for.
 * @param result `OGS_DONE` on success, `OGS_ETIMEDOUT` if the MB-SMF did not answer, else `OGS_ERROR`.
 * @param subscribe_rsp_data The ContextStatusSubscribeRspData of the creation (the subscription as created, the
 *                           immediate reports and the MBS context information); `NULL` for other results and for the
 *                           modification of a subscription. Valid during the callback only.
 * @param problem_details The ProblemDetails of a failure if there was one, else `NULL`. Valid during the callback only.
 * @param data The pointer given with the request.
 */
typedef void (*mb_smf_sc_mbs_context_subscription_cb)(mb_smf_sc_mbs_context_t *context, int result,
                                         const OpenAPI_context_status_subscribe_rsp_data_t *subscribe_rsp_data,
                                         const OpenAPI_problem_details_t *problem_details, void *data);

/** Callback for the result of the deletion of a subscription
 *
 * @param context The context the request was sent for.
 * @param result `OGS_DONE` on success, `OGS_ETIMEDOUT` if the MB-SMF did not answer, else `OGS_ERROR`.
 * @param problem_details The ProblemDetails of a failure if there was one, else `NULL`. Valid during the callback only.
 * @param data The pointer given with the request.
 */
typedef void (*mb_smf_sc_mbs_context_unsubscribe_cb)(mb_smf_sc_mbs_context_t *context, int result,
                                         const OpenAPI_problem_details_t *problem_details, void *data);

/** Callback for an event of the subscription, from a ContextStatusNotify of the MB-SMF
 *
 * @param context The context the notification is for.
 * @param report One event that was reported, valid during the callback only.
 * @param data The pointer given with the subscription.
 */
typedef void (*mb_smf_sc_mbs_context_notify_cb)(mb_smf_sc_mbs_context_t *context,
                                                const OpenAPI_context_status_event_report_t *report, void *data);

/** Make the context of a multicast MBS session
 *
 * Nothing is sent to the MB-SMF.
 *
 * @param mbs_session_id The MBS Session ID of the session (its TMGI and/or SSM). Copied.
 * @param area_session_id The Area Session ID of the part of a location dependent session, `NULL` if it is not location
 *                        dependent. Copied.
 * @return The new context, to be freed with mb_smf_sc_mbs_context_free().
 */
MB_SMF_CLIENT_API mb_smf_sc_mbs_context_t *mb_smf_sc_mbs_context_new(const OpenAPI_mbs_session_id_t *mbs_session_id,
                                                                     const uint16_t *area_session_id);

/** Free a context
 *
 * Nothing is sent to the MB-SMF (use mb_smf_sc_mbs_context_unsubscribe() first to end the subscription); requests that
 * are still waiting for an answer are forgotten.
 */
MB_SMF_CLIENT_API void mb_smf_sc_mbs_context_free(mb_smf_sc_mbs_context_t *context);

/** Update the MBS session context: start or terminate the MBS data reception of the session
 *
 * The request is the one of an SMF: it carries the requested action and, if unicast transport is used over N19mb, the DL
 * GTP-U F-TEID of the UPF (as an F-TEID with interface type N19mb).
 *
 * @param context The context.
 * @param action Start or terminate MBS data reception.
 * @param dl_teid The TEID of the UPF for downlink, used where @a dl_ipv4 or @a dl_ipv6 is given.
 * @param dl_ipv4 IPv4 address of the UPF for the DL GTP-U tunnel (unicast transport over N19mb) or `NULL`.
 * @param dl_ipv6 IPv6 address of the UPF for the DL GTP-U tunnel (unicast transport over N19mb) or `NULL`.
 * @param callback Called with the result.
 * @param callback_data Passed to @a callback.
 * @return `true` if the request was sent, `false` if it was not (an update is already waiting for an answer, the
 *         NF instance of this consumer is not known, bad parameters).
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_context_update(mb_smf_sc_mbs_context_t *context,
                                                    mb_smf_sc_mbs_context_action_t action, uint32_t dl_teid,
                                                    const struct in_addr *dl_ipv4, const struct in6_addr *dl_ipv6,
                                                    mb_smf_sc_mbs_context_update_cb callback, void *callback_data);

/** Create the subscription to the events of the MBS session context (and ask for information about the session)
 *
 * @param context The context.
 * @param events The events to subscribe to, the ORed mb_smf_sc_mbs_context_event_t values. An SMF subscribes to
 *               `MBS_CONTEXT_EVENTS_SMF`.
 * @param one_time_events The part of @a events that are to be reported once; the others are reported continuously.
 * @param immediate_report_events The part of @a events for which the current status is asked for in the response.
 * @param expiry_time The time up to which the subscription is wanted, 0 for none.
 * @param notify_uri The URI where the MB-SMF is to send the ContextStatusNotify requests. The application receives them
 *                   there and gives them to mb_smf_sc_mbs_context_notify().
 * @param notify_callback Called for each event that a notification reports.
 * @param notify_callback_data Passed to @a notify_callback.
 * @param callback Called with the result of the request.
 * @param callback_data Passed to @a callback.
 * @return `true` if the request was sent, `false` if it was not.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_context_subscribe(mb_smf_sc_mbs_context_t *context, uint32_t events,
                                                       uint32_t one_time_events, uint32_t immediate_report_events,
                                                       time_t expiry_time, const char *notify_uri,
                                                       mb_smf_sc_mbs_context_notify_cb notify_callback,
                                                       void *notify_callback_data,
                                                       mb_smf_sc_mbs_context_subscription_cb callback,
                                                       void *callback_data);

/** Modify the subscription: its events, its notification URI or its lifetime
 *
 * @param context The context, with a subscription that the MB-SMF created.
 * @param events The events that the subscription is to have, 0 to leave them as they are.
 * @param one_time_events The part of @a events that are to be reported once.
 * @param expiry_time The new time up to which the subscription is wanted (to extend it), 0 to leave it as it is.
 * @param notify_uri The new notification URI, `NULL` to leave it as it is.
 * @param callback Called with the result.
 * @param callback_data Passed to @a callback.
 * @return `true` if the request was sent, `false` if it was not (no such subscription, nothing to modify, ...).
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_context_subscription_modify(mb_smf_sc_mbs_context_t *context, uint32_t events,
                                                                 uint32_t one_time_events, time_t expiry_time,
                                                                 const char *notify_uri,
                                                                 mb_smf_sc_mbs_context_subscription_cb callback,
                                                                 void *callback_data);

/** Delete the subscription to the events of the MBS session context
 *
 * @param context The context, with a subscription that the MB-SMF created.
 * @param callback Called with the result.
 * @param callback_data Passed to @a callback.
 * @return `true` if the request was sent, `false` if it was not (no such subscription, a deletion is waiting already).
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_context_unsubscribe(mb_smf_sc_mbs_context_t *context,
                                                         mb_smf_sc_mbs_context_unsubscribe_cb callback,
                                                         void *callback_data);

/** Receive a ContextStatusNotify request of the MB-SMF
 *
 * The application owns the server at the notification URI. It gives each request it receives there to this function,
 * which finds the context by the notification correlation ID, calls the notify callback of the subscription for each
 * event reported and returns the response to send ("204 No Content", or a ProblemDetails response for a request that is
 * not understood or not for a subscription of this consumer).
 *
 * @param request The request received.
 * @return The response to send to the MB-SMF, owned by the caller (send it with ogs_sbi_server_send_response()).
 */
MB_SMF_CLIENT_API ogs_sbi_response_t *mb_smf_sc_mbs_context_notify(const ogs_sbi_request_t *request);

/** @} */

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

#endif /* _MB_SMF_MBS_CONTEXT_H_ */
