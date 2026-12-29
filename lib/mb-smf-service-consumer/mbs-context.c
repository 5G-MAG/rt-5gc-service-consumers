/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The MBS session context of a multicast MBS session at the MB-SMF, for an NF Service Consumer such as the SMF.
 */
#include <stdint.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "nmbsmf-mbs-context-build.h"
#include "nmbsmf-mbs-context-handle.h"
#include "priv_mbs-context.h"

#include "mbs-context.h"

static OGS_LIST(__contexts);

/*==================== Public API ====================*/

MB_SMF_CLIENT_API mb_smf_sc_mbs_context_t *mb_smf_sc_mbs_context_new(const OpenAPI_mbs_session_id_t *mbs_session_id,
                                                                     const uint16_t *area_session_id)
{
    if (!mbs_session_id) return NULL;

    _priv_mbs_context_t *context = ogs_calloc(1, sizeof(*context));
    ogs_uuid_t uuid;
    char uuid_str[OGS_UUID_FORMATTED_LENGTH + 1];

    context->mbs_session_id = OpenAPI_mbs_session_id_copy(NULL, (OpenAPI_mbs_session_id_t*)mbs_session_id);
    if (!context->mbs_session_id) {
        ogs_free(context);
        return NULL;
    }
    if (area_session_id) {
        context->has_area_session_id = true;
        context->area_session_id = *area_session_id;
    }
    context->sbi_object = _ref_count_sbi_object_new();

    /* a notification finds its subscription by the correlation ID, so no two contexts have the same */
    ogs_uuid_get(&uuid);
    ogs_uuid_format(uuid_str, &uuid);
    context->correlation_id = ogs_strdup(uuid_str);

    ogs_list_add(&__contexts, context);

    return _priv_mbs_context_to_public(context);
}

MB_SMF_CLIENT_API void mb_smf_sc_mbs_context_free(mb_smf_sc_mbs_context_t *ctx)
{
    _priv_mbs_context_t *context = _priv_mbs_context_from_public(ctx);
    if (!context) return;

    ogs_list_remove(&__contexts, context);

    if (context->mbs_session_id) OpenAPI_mbs_session_id_free(context->mbs_session_id);
    if (context->subscription_id) ogs_free(context->subscription_id);
    if (context->subscription_routing_binding) ogs_free(context->subscription_routing_binding);
    if (context->correlation_id) ogs_free(context->correlation_id);
    if (context->notify_uri) ogs_free(context->notify_uri);
    /* the transactions that wait for an answer go with the object */
    _ref_count_sbi_object_unref(context->sbi_object);
    ogs_free(context);
}

static bool __send(_priv_mbs_context_t *context, ogs_sbi_build_f build, void *params)
{
    OpenAPI_service_name_e service_type = OpenAPI_service_name_nmbsmf_mbssession;
    ogs_sbi_discovery_option_t *discovery_option = NULL;

    if (!context->discovered) {
        discovery_option = ogs_sbi_discovery_option_new();
        OGS_SBI_FEATURES_SET(discovery_option->requester_features, OGS_SBI_NNRF_DISC_SERVICE_MAP);
        ogs_sbi_discovery_option_add_service_names(discovery_option, service_type);
        if (context->mbs_session_id->tmgi && context->mbs_session_id->tmgi->plmn_id &&
                context->mbs_session_id->tmgi->plmn_id->mcc && context->mbs_session_id->tmgi->plmn_id->mnc) {
            ogs_plmn_id_t plmn_id;
            const char *mnc = context->mbs_session_id->tmgi->plmn_id->mnc;
            ogs_plmn_id_build(&plmn_id, atoi(context->mbs_session_id->tmgi->plmn_id->mcc), atoi(mnc), strlen(mnc));
            ogs_sbi_discovery_option_add_target_plmn_list(discovery_option, &plmn_id);
        }
    }

    ogs_sbi_xact_t *xact = ogs_sbi_xact_add(0, _ref_count_sbi_object_ptr(context->sbi_object), service_type,
                                            discovery_option, build, context, params);
    if (!xact) {
        if (discovery_option) ogs_sbi_discovery_option_free(discovery_option);
        return false;
    }

    return ogs_sbi_discover_and_send(xact) == OGS_OK;
}

static void __wait_for(_priv_mbs_context_pending_t *pending, void *callback, void *callback_data)
{
    pending->waiting = true;
    pending->callback = callback;
    pending->callback_data = callback_data;
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_context_update(mb_smf_sc_mbs_context_t *ctx, mb_smf_sc_mbs_context_action_t action,
                                                    uint32_t dl_teid, const struct in_addr *dl_ipv4,
                                                    const struct in6_addr *dl_ipv6,
                                                    mb_smf_sc_mbs_context_update_cb callback, void *callback_data)
{
    _priv_mbs_context_t *context = _priv_mbs_context_from_public(ctx);
    if (!context || context->update.waiting) return false;
    if (action != MBS_CONTEXT_ACTION_START && action != MBS_CONTEXT_ACTION_TERMINATE) return false;
    if (!_nmbsmf_mbs_context_nf_instance_id()) {
        ogs_error("No NF Instance ID for this consumer: cannot send a ContextUpdate");
        return false;
    }

    _priv_mbs_context_update_params_t params = {
        .action = action,
        .dl_teid = dl_teid,
        .dl_ipv4 = dl_ipv4,
        .dl_ipv6 = dl_ipv6
    };

    __wait_for(&context->update, callback, callback_data);
    if (!__send(context, _nmbsmf_mbs_context_build_update, &params)) {
        memset(&context->update, 0, sizeof(context->update));
        return false;
    }
    return true;
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_context_subscribe(mb_smf_sc_mbs_context_t *ctx, uint32_t events,
                                                       uint32_t one_time_events, uint32_t immediate_report_events,
                                                       time_t expiry_time, const char *notify_uri,
                                                       mb_smf_sc_mbs_context_notify_cb notify_callback,
                                                       void *notify_callback_data,
                                                       mb_smf_sc_mbs_context_subscription_cb callback,
                                                       void *callback_data)
{
    _priv_mbs_context_t *context = _priv_mbs_context_from_public(ctx);
    if (!context || context->subscribe.waiting || context->subscription_id) return false;
    if (!(events & MBS_CONTEXT_EVENTS_SMF) || !notify_uri || !notify_uri[0]) return false;
    if (!_nmbsmf_mbs_context_nf_instance_id()) {
        ogs_error("No NF Instance ID for this consumer: cannot send a ContextStatusSubscribe");
        return false;
    }

    context->events = events & MBS_CONTEXT_EVENTS_SMF;
    context->one_time_events = one_time_events & context->events;
    context->immediate_report_events = immediate_report_events & context->events;
    context->expiry_time = expiry_time;
    if (context->notify_uri) ogs_free(context->notify_uri);
    context->notify_uri = ogs_strdup(notify_uri);
    context->notify_callback = notify_callback;
    context->notify_callback_data = notify_callback_data;

    __wait_for(&context->subscribe, callback, callback_data);
    if (!__send(context, _nmbsmf_mbs_context_build_subscribe, NULL)) {
        memset(&context->subscribe, 0, sizeof(context->subscribe));
        return false;
    }
    return true;
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_context_subscription_modify(mb_smf_sc_mbs_context_t *ctx, uint32_t events,
                                                                 uint32_t one_time_events, time_t expiry_time,
                                                                 const char *notify_uri,
                                                                 mb_smf_sc_mbs_context_subscription_cb callback,
                                                                 void *callback_data)
{
    _priv_mbs_context_t *context = _priv_mbs_context_from_public(ctx);
    if (!context || context->modify.waiting || !context->subscription_id) return false;
    events &= MBS_CONTEXT_EVENTS_SMF;
    if (!events && !expiry_time && !notify_uri) return false; /* nothing to modify */

    _priv_mbs_context_modify_params_t params = {
        .events = events,
        .one_time_events = one_time_events & events,
        .expiry_time = expiry_time,
        .notify_uri = notify_uri
    };

    __wait_for(&context->modify, callback, callback_data);
    if (!__send(context, _nmbsmf_mbs_context_build_modify, &params)) {
        memset(&context->modify, 0, sizeof(context->modify));
        return false;
    }

    /* what the subscription is meant to be (the MB-SMF's answer then gives its expiry time) */
    if (events) {
        context->events = events;
        context->one_time_events = params.one_time_events;
    }
    if (notify_uri) {
        if (context->notify_uri) ogs_free(context->notify_uri);
        context->notify_uri = ogs_strdup(notify_uri);
    }
    return true;
}

MB_SMF_CLIENT_API bool mb_smf_sc_mbs_context_unsubscribe(mb_smf_sc_mbs_context_t *ctx,
                                                         mb_smf_sc_mbs_context_unsubscribe_cb callback,
                                                         void *callback_data)
{
    _priv_mbs_context_t *context = _priv_mbs_context_from_public(ctx);
    if (!context || context->unsubscribe.waiting || !context->subscription_id) return false;

    __wait_for(&context->unsubscribe, callback, callback_data);
    if (!__send(context, _nmbsmf_mbs_context_build_unsubscribe, NULL)) {
        memset(&context->unsubscribe, 0, sizeof(context->unsubscribe));
        return false;
    }
    return true;
}

MB_SMF_CLIENT_API ogs_sbi_response_t *mb_smf_sc_mbs_context_notify(const ogs_sbi_request_t *request)
{
    return _nmbsmf_mbs_context_notify(request);
}

/*==================== Library internals ====================*/

_priv_mbs_context_t *_mbs_context_from_sbi_object(const ogs_sbi_object_t *sbi_object)
{
    _priv_mbs_context_t *context;

    if (!sbi_object) return NULL;
    ogs_list_for_each(&__contexts, context) {
        if (_ref_count_sbi_object_ptr(context->sbi_object) == sbi_object) return context;
    }
    return NULL;
}

_priv_mbs_context_t *_mbs_context_find_by_correlation_id(const char *correlation_id)
{
    _priv_mbs_context_t *context;

    if (!correlation_id) return NULL;
    ogs_list_for_each(&__contexts, context) {
        if (context->correlation_id && !strcmp(context->correlation_id, correlation_id)) return context;
    }
    return NULL;
}

void _mbs_context_free_all(void)
{
    _priv_mbs_context_t *context, *next;

    ogs_list_for_each_safe(&__contexts, next, context) {
        mb_smf_sc_mbs_context_free(_priv_mbs_context_to_public(context));
    }
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
