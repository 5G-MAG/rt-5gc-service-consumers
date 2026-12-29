/*
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2025 British Broadcasting Corporation
 * Author(s): David Waring <david.waring2@bbc.co.uk>
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/mbs_service_type.h"
#include "openapi/model/mbs_session_activity_status.h"
#include "openapi/model/status_subscribe_req_data.h"

#include "macros.h"
#include "context.h"
#include "log.h"
#include "priv_arp.h"
#include "priv_ncgi-tai.h"
#include "priv_ncgi.h"
#include "priv_tai.h"
#include "priv_ssm-addr.h"
#include "priv_associated-session-id.h"
#include "priv_mbs-security-context.h"
#include "priv_mbs-session.h"
#include "binding-indication.h"
#include "priv_civic-address.h"
#include "priv_ext-mbs-service-area.h"
#include "priv_flow-description.h"
#include "priv_mbs-fsa-id.h"
#include "priv_mbs-media-comp.h"
#include "priv_mbs-media-info.h"
#include "priv_mbs-qos-req.h"
#include "priv_mbs-service-area.h"
#include "priv_mbs-service-info.h"
#include "priv_mbs-status-subscription.h"
#include "utils.h"

#include "nmbsmf-mbs-session-build.h"


static void __allocate_notification_server(_priv_mbs_status_subscription_t *subscription);
static ogs_sbi_server_t *__new_sbi_server(const ogs_sockaddr_t *address);
static OpenAPI_mbs_session_id_t *__make_mbs_session_id(_priv_mbs_session_t *session, OpenAPI_ssm_t **ssm_ptr);

static ogs_sbi_server_t *fixed_port_notifications = NULL;

static OpenAPI_ext_mbs_session_t *__make_ext_mbs_session(_priv_mbs_session_t *session, bool for_update);

/* Library Internals */

// MBS Session builders

ogs_sbi_request_t *_nmbsmf_mbs_session_build_create(void *context, void *data)
{
    _priv_mbs_session_t *session = (_priv_mbs_session_t*)context;

    ogs_sbi_message_t msg;

    memset(&msg, 0, sizeof(msg));
    msg.h.method = (char*)OGS_SBI_HTTP_METHOD_POST;
    msg.h.service.name = (char*)OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION;
    msg.h.api.version = (char*)OGS_SBI_API_V1;
    msg.h.resource.component[0] = (char*)OGS_SBI_RESOURCE_NAME_MBS_SESSIONS;
    msg.http.content_type = (char*)OGS_SBI_CONTENT_JSON_TYPE;

    OpenAPI_ext_mbs_session_t *ext_mbs_session = __make_ext_mbs_session(session, false);
    if (!ext_mbs_session) return NULL;

    /* Add first subscription */
    _priv_mbs_status_subscription_t *subsc = NULL;
    if (!ogs_list_empty(&session->new_subscriptions)) {
        subsc = ogs_list_first(&session->new_subscriptions);
    } else if (session->active_subscriptions && ogs_hash_count(session->active_subscriptions) > 0) {
        ogs_hash_index_t *it = ogs_hash_first(session->active_subscriptions);
        subsc = _priv_mbs_status_subscription_from_public(ogs_hash_this_val(it));
    }
    if (subsc) {
        OpenAPI_list_t *subsc_events = NULL;
        if (subsc->flags & MBS_SESSION_EVENT_MBS_REL_TMGI_EXPIRY) {
            OpenAPI_mbs_session_event_t *event = OpenAPI_mbs_session_event_create(
                                                            OpenAPI_mbs_session_event_type_MBS_REL_TMGI_EXPIRY);
            subsc_events = OpenAPI_list_create();
            OpenAPI_list_add(subsc_events, event);
        }
        if (subsc->flags & MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS) {
            OpenAPI_mbs_session_event_t *event = OpenAPI_mbs_session_event_create(
                                                            OpenAPI_mbs_session_event_type_BROADCAST_DELIVERY_STATUS);
            if (!subsc_events) subsc_events = OpenAPI_list_create();
            OpenAPI_list_add(subsc_events, event);
        }
        if (subsc->flags & MBS_SESSION_EVENT_INGRESS_TUNNEL_ADD_CHANGE) {
            OpenAPI_mbs_session_event_t *event = OpenAPI_mbs_session_event_create(
                                                            OpenAPI_mbs_session_event_type_INGRESS_TUNNEL_ADD_CHANGE);
            if (!subsc_events) subsc_events = OpenAPI_list_create();
            OpenAPI_list_add(subsc_events, event);
        }
        if (subsc_events) {
            char *correlation_id = subsc->correlation_id?ogs_strdup(subsc->correlation_id):NULL;
            char *notify_uri = NULL;
            __allocate_notification_server(subsc);
            if (subsc->cache->notif_url) {
                notify_uri = ogs_strdup(subsc->cache->notif_url);
            }
            ext_mbs_session->mbs_session_subsc = OpenAPI_mbs_session_subscription_create(
                                                     false, /* is_mbs_session_id_null */
                                                     NULL, /* mbs_session_id: not in MBS Session create */
                                                     false, 0, /* area_session_id: not in MBS Session create */
                                                     subsc_events, /* event_list: must have at least 1 entry */
                                                     notify_uri, /* notify_uri: write-only */
                                                     correlation_id, /* notify_correlation_id: write-only */
                                                     NULL, /* expiry_time (TODO) */
                                                     ogs_strdup(NF_INSTANCE_ID(ogs_sbi_self()->nf_instance)), /* nfc_instance_id: write-only */
                                                     NULL /* mbs_session_subsc_uri: read-only */
                                                 );
        }
    }

    /* Create the request */
    /* The Create request declares the optional features of the API that this consumer supports.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 6.2.6.2.2. */
    msg.CreateReqData = OpenAPI_create_req_data_create(ext_mbs_session,
                                                       ogs_msprintf("%x", MB_SMF_SC_FEATURE_MOCNS | MB_SMF_SC_FEATURE_REDCAP));

    /* message => request for CreateReqData is not implemented, so do so here */
    cJSON *json = OpenAPI_create_req_data_convertToJSON(msg.CreateReqData);
    char *body = cJSON_PrintUnformatted(json);
    cJSON_Delete(json);

    ogs_sbi_request_t *req = ogs_sbi_build_request(&msg);
    ogs_expect(req);

    req->http.content = body;
    req->http.content_length = body?strlen(body):0;
    /* The body is set here, so the builder did not set the header that says it is JSON.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 6.2.2.2.2. */
    ogs_sbi_header_set(req->http.headers, OGS_SBI_CONTENT_TYPE, OGS_SBI_CONTENT_JSON_TYPE);

    if (msg.CreateReqData) OpenAPI_create_req_data_free(msg.CreateReqData);

    ogs_debug("CreateReqData: %s", body);

    return req;
}

ogs_sbi_request_t *_nmbsmf_mbs_session_build_update(void *context, void *data)
{
    _priv_mbs_session_t *session = (_priv_mbs_session_t*)context;

    ogs_sbi_message_t msg;

    memset(&msg, 0, sizeof(msg));
    msg.h.method = (char*)OGS_SBI_HTTP_METHOD_PATCH;
    msg.h.service.name = (char*)OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION;
    msg.h.api.version = (char*)OGS_SBI_API_V1;
    msg.http.content_type = (char*)OGS_SBI_CONTENT_PATCH_TYPE;
    msg.h.resource.component[0] = (char*)OGS_SBI_RESOURCE_NAME_MBS_SESSIONS;
    msg.h.resource.component[1] = session->id;
    /* The session is addressed with the Binding Indication that its MB-SMF gave for it.
     * Basis: 3GPP TS 29.500 V19.7.1, clause 6.12.2. */
    _binding_indication_set_routing(&msg, session->routing_binding);
    msg.PatchItemList = OpenAPI_list_create();

    ogs_list_t *patches = _mbs_session_patch_list(session);
    if (patches) {
        _json_patch_t *next, *patch;
        ogs_list_for_each_safe(patches, next, patch) {
            ogs_list_remove(patches, patch);
            OpenAPI_list_add(msg.PatchItemList, patch->item);
            ogs_free(patch);
        }
        ogs_free(patches);
    }

    ogs_sbi_request_t *req = ogs_sbi_build_request(&msg);
    ogs_expect(req);

    if (msg.PatchItemList) {
        OpenAPI_lnode_t *node = NULL;
        OpenAPI_list_for_each(msg.PatchItemList, node) {
            OpenAPI_patch_item_free(node->data);
        }
        OpenAPI_list_free(msg.PatchItemList);
    }

    return req;
}

ogs_sbi_request_t *_nmbsmf_mbs_session_build_remove(void *context, void *data)
{
    _priv_mbs_session_t *session = (_priv_mbs_session_t*)context;

    ogs_sbi_message_t msg;

    memset(&msg, 0, sizeof(msg));
    msg.h.method = (char*)OGS_SBI_HTTP_METHOD_DELETE;
    msg.h.service.name = (char*)OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION;
    msg.h.api.version = (char *)OGS_SBI_API_V1;
    msg.h.resource.component[0] = (char *)OGS_SBI_RESOURCE_NAME_MBS_SESSIONS;
    msg.h.resource.component[1] = session->id;
    /* The session is addressed with the Binding Indication that its MB-SMF gave for it.
     * Basis: 3GPP TS 29.500 V19.7.1, clause 6.12.2. */
    _binding_indication_set_routing(&msg, session->routing_binding);

    ogs_sbi_request_t *req = ogs_sbi_build_request(&msg);

    return req;
}

// MBS Session Status Subscription builders

ogs_sbi_request_t *_nmbsmf_mbs_session_build_status_subscription_create(void *context, void *data)
{
    _priv_mbs_session_t *session = (_priv_mbs_session_t*)context;
    _priv_mbs_status_subscription_t *subsc = (_priv_mbs_status_subscription_t*)data;

    ogs_sbi_message_t msg;

    memset(&msg, 0, sizeof(msg));
    msg.h.method = (char*)OGS_SBI_HTTP_METHOD_POST;
    msg.h.service.name = (char*)OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION;
    msg.h.api.version = (char *)OGS_SBI_API_V1;
    msg.h.resource.component[0] = (char *)OGS_SBI_RESOURCE_NAME_MBS_SESSIONS;
    msg.h.resource.component[1] = (char *)OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS;

    char *body = NULL;

    OpenAPI_mbs_session_id_t *mbs_session_id = __make_mbs_session_id(session, NULL);

    bool has_area_session_id = (subsc->area_session_id != 0);
    int area_session_id = subsc->area_session_id;

    /* The subscription to a location dependent MBS session names its Area Session ID, by default that of the session.
     * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.7. */
    if (!has_area_session_id && session->session.location_dependent && session->session.area_session_id) {
        has_area_session_id = true;
        area_session_id = *session->session.area_session_id;
    }

    OpenAPI_list_t *event_list = NULL;
    static const struct {
        mb_smf_sc_mbs_session_event_type_t t;
        OpenAPI_mbs_session_event_type_e e;
    } flags[] = {
        {MBS_SESSION_EVENT_MBS_REL_TMGI_EXPIRY, OpenAPI_mbs_session_event_type_MBS_REL_TMGI_EXPIRY},
        {MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS, OpenAPI_mbs_session_event_type_BROADCAST_DELIVERY_STATUS},
        {MBS_SESSION_EVENT_INGRESS_TUNNEL_ADD_CHANGE, OpenAPI_mbs_session_event_type_INGRESS_TUNNEL_ADD_CHANGE}
    };

    int i;
    for (i = 0; i<sizeof(flags)/sizeof(flags[0]); i++) {
        if (subsc->flags & flags[i].t) {
            if (!event_list) event_list = OpenAPI_list_create();
            OpenAPI_mbs_session_event_t *event = OpenAPI_mbs_session_event_create(flags[i].e);
            OpenAPI_list_add(event_list, event);
        }
    }

    char *notify_uri = (subsc->cache && subsc->cache->notif_url)?ogs_strdup(subsc->cache->notif_url):NULL;

    char *notify_correlation_id = subsc->correlation_id?ogs_strdup(subsc->correlation_id):NULL;

    /* The expiry time of the subscription is in seconds (time_t), the time that the SBI makes a DateTime of is in microseconds.
     * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.7. */
    char *expiry_time = (subsc->expiry_time!=0)?ogs_sbi_gmtime_string(ogs_time_from_sec(subsc->expiry_time)):NULL;

    char *nfc_instance_id = NF_INSTANCE_ID(ogs_sbi_self()->nf_instance);
    if (nfc_instance_id) nfc_instance_id = ogs_strdup(nfc_instance_id);

    OpenAPI_mbs_session_subscription_t *subscription = OpenAPI_mbs_session_subscription_create(
                                                                false,
                                                                mbs_session_id,
                                                                has_area_session_id, area_session_id,
                                                                event_list,
                                                                notify_uri,
                                                                notify_correlation_id,
                                                                expiry_time,
                                                                nfc_instance_id,
                                                                NULL /* Read-Only */);

    ogs_assert(subscription);

    OpenAPI_status_subscribe_req_data_t *req_data = OpenAPI_status_subscribe_req_data_create(subscription);
    ogs_assert(req_data);

    cJSON *json = OpenAPI_status_subscribe_req_data_convertToJSON(req_data);
    if (json) {
        body = cJSON_PrintUnformatted(json);
        cJSON_Delete(json);
    }

    ogs_sbi_request_t *req = ogs_sbi_build_request(&msg);
    req->http.content = body;
    req->http.content_length = body?strlen(body):0;
    /* The body is set here, so the builder did not set the header that says it is JSON.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 6.2.2.2.2. */
    ogs_sbi_header_set(req->http.headers, OGS_SBI_CONTENT_TYPE, OGS_SBI_CONTENT_JSON_TYPE);

    OpenAPI_status_subscribe_req_data_free(req_data);

    return req;
}

ogs_sbi_request_t *_nmbsmf_mbs_session_build_status_subscription_update(void *context, void *data)
{
    _priv_mbs_session_t *session = (_priv_mbs_session_t*)context;
    _priv_mbs_status_subscription_t *subsc = (_priv_mbs_status_subscription_t*)data;

    ogs_sbi_message_t msg;

    memset(&msg, 0, sizeof(msg));
    msg.h.method = (char*)OGS_SBI_HTTP_METHOD_PATCH;
    msg.h.service.name = (char*)OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION;
    msg.h.api.version = (char *)OGS_SBI_API_V1;
    msg.h.resource.component[0] = (char *)OGS_SBI_RESOURCE_NAME_MBS_SESSIONS;
    msg.h.resource.component[1] = (char *)OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS;
    msg.h.resource.component[2] = subsc->id;
    /* The subscription is addressed with the Binding Indication that its MB-SMF gave for it.
     * Basis: 3GPP TS 29.500 V19.7.1, clause 6.12.2. */
    _binding_indication_set_routing(&msg, subsc->routing_binding);
    msg.http.content_type = (char*)OGS_SBI_CONTENT_PATCH_TYPE;

    msg.PatchItemList = OpenAPI_list_create();

    ogs_list_t *patches = _mbs_session_patch_list(session);
    if (patches) {
        _json_patch_t *patch, *next;
        ogs_list_for_each_safe(patches, next, patch) {
            ogs_list_remove(patches, patch);
            OpenAPI_list_add(msg.PatchItemList, patch->item);
            ogs_free(patch);
        }
        ogs_free(patches);
    }

    ogs_sbi_request_t *req = ogs_sbi_build_request(&msg);

    return req;
}

ogs_sbi_request_t *_nmbsmf_mbs_session_build_status_subscription_delete(void *context, void *data)
{
    //_priv_mbs_session_t *session = (_priv_mbs_session_t*)context;
    _priv_mbs_status_subscription_t *subsc = (_priv_mbs_status_subscription_t*)data;

    ogs_sbi_message_t msg;

    memset(&msg, 0, sizeof(msg));
    msg.h.method = (char*)OGS_SBI_HTTP_METHOD_DELETE;
    msg.h.service.name = (char*)OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION;
    msg.h.api.version = (char *)OGS_SBI_API_V1;
    msg.h.resource.component[0] = (char *)OGS_SBI_RESOURCE_NAME_MBS_SESSIONS;
    msg.h.resource.component[1] = (char *)OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS;
    msg.h.resource.component[2] = subsc->id;
    /* The subscription is addressed with the Binding Indication that its MB-SMF gave for it.
     * Basis: 3GPP TS 29.500 V19.7.1, clause 6.12.2. */
    _binding_indication_set_routing(&msg, subsc->routing_binding);

    ogs_sbi_request_t *req = ogs_sbi_build_request(&msg);

    return req;
}

void _notification_server_free(ogs_sbi_server_t *server)
{
    if (!server || fixed_port_notifications == server) return;

    server->actions->stop(server);
    ogs_sbi_server_remove(server);
}

void _tidy_fixed_notification_server()
{
    if (!fixed_port_notifications) return;
    fixed_port_notifications->actions->stop(fixed_port_notifications);
    ogs_sbi_server_remove(fixed_port_notifications);
}

/* Private functions */

static void __allocate_notification_server(_priv_mbs_status_subscription_t *subsc)
{
    if (subsc->cache->notif_server) return; /* Already got a server allocated */

    const ogs_sockaddr_t *notif_address = _context_get_notification_address();

    if (!notif_address) {
        /* if not configured, use ephemeral port on IPv4 any address */
        static const ogs_sockaddr_t any_ephemeral_v4 = { .sa = { .sa_family = AF_INET } };
        notif_address = &any_ephemeral_v4;
    }

    bool is_ephemeral = false;
    if (notif_address->ogs_sa_family == AF_INET) {
        if (notif_address->sin.sin_port == 0) {
            is_ephemeral = true;
        }
    } else if (notif_address->ogs_sa_family == AF_INET6) {
        if (notif_address->sin6.sin6_port == 0) {
            is_ephemeral = true;
        }
    }

    ogs_sbi_header_t header;
    memset(&header, 0, sizeof(header));
    header.service.name = (char*)"mbs-session-notify";
    header.api.version = (char*)"v1";

    if (is_ephemeral) {
        /* ephemeral port, allocate new server, notifications to come in at root */
        subsc->cache->notif_server = __new_sbi_server(notif_address);
        if (subsc->cache->notif_server) {
            header.resource.component[0] = (char*)"notification";
            subsc->cache->notif_url = ogs_sbi_server_uri(subsc->cache->notif_server, &header);
        }
    } else {
        if (!fixed_port_notifications) fixed_port_notifications = __new_sbi_server(notif_address);
        if (fixed_port_notifications) {
            ogs_uuid_t uuid;
            char id[OGS_UUID_FORMATTED_LENGTH + 1];

            ogs_uuid_get(&uuid);
            ogs_uuid_format(id, &uuid);
            header.resource.component[0] = id;
            subsc->cache->notif_server = fixed_port_notifications;
            subsc->cache->notif_url = ogs_sbi_server_uri(subsc->cache->notif_server, &header);
        }
    }
}

static ogs_sbi_server_t *__new_sbi_server(const ogs_sockaddr_t *address)
{
    ogs_sbi_server_t *svr = ogs_sbi_server_add(NULL, OpenAPI_uri_scheme_http, (ogs_sockaddr_t*)address, NULL);
    if (svr) {
        svr->actions->start(svr, ogs_sbi_server_handler);
        if ((address->ogs_sa_family == AF_INET && address->sin.sin_port == 0) ||
            (address->ogs_sa_family == AF_INET6 && address->sin6.sin6_port == 0)) {
            /* Retrieve bound address to get port number of ephemeral port */
            char buf[OGS_ADDRSTRLEN];
            socklen_t len = ogs_sockaddr_len(&svr->node.sock->local_addr);
            getsockname(svr->node.sock->fd, (struct sockaddr*)&svr->node.sock->local_addr, &len);
            ogs_freeaddrinfo(svr->node.addr);
            ogs_copyaddrinfo(&svr->node.addr, &svr->node.sock->local_addr);
            ogs_info("Ephemeral notification server(%s) [%s://%s]:%u", svr->interface ? svr->interface : "",
                     svr->ssl_ctx ? "https" : "http", OGS_ADDR(svr->node.addr, buf), OGS_PORT(svr->node.addr));
        }
    }
    return svr;
}

static OpenAPI_mbs_session_id_t *__make_mbs_session_id(_priv_mbs_session_t *session, OpenAPI_ssm_t **ssm_ptr)
{
    OpenAPI_mbs_session_id_t *mbs_session_id = _mbs_session_create_mbs_session_id(session);
    /* Build the flat top-level "ssm" field from the session's own SSM address rather than from
       mbs_session_id->ssm. The two are distinct: mbsSessionId.ssm is unset for a BROADCAST session,
       whose session identifier is a TMGI, while this field carries the content-delivery address and
       applies to both session types. Deriving it from mbsSessionId would leave it empty for every
       BROADCAST session. */
    if (ssm_ptr) {
        OpenAPI_ssm_t *ssm = _ssm_addr_to_openapi(session->session.ssm);
        /* A session need not have an SSM, in which case there is nothing to copy.
           OpenAPI_ssm_copy() asserts on a NULL source rather than tolerating it. */
        if (ssm) {
            *ssm_ptr = OpenAPI_ssm_copy(*ssm_ptr, ssm);
            OpenAPI_ssm_free(ssm);
        }
    }
    return mbs_session_id;
}

static OpenAPI_ext_mbs_session_t *__make_ext_mbs_session(_priv_mbs_session_t *session, bool for_update)
{
    OpenAPI_ext_mbs_session_t *ext_mbs_session = NULL;

    /* The external MBS service area is only for N33: Nmbsmf carries the area as TAI and cell lists (the NEF translates
     * the external one). A session holding one is refused, not sent with the area left out, because the MB-SMF would
     * then take the session for one without a service area.
     * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.6; 3GPP TS 26.502 V19.6.0, clause 4.5.9. */
    if (session->session.ext_mbs_service_area &&
        ogs_list_count(&session->session.ext_mbs_service_area->geographic_areas) +
                ogs_list_count(&session->session.ext_mbs_service_area->civic_addresses) > 0
       ) {
        ogs_error("The external MBS service area cannot be sent to the MB-SMF (extMbsServiceArea is for N33 only): "
                  "give the MBS service area as TAI and cell lists");
        return NULL;
    }

    OpenAPI_ssm_t *ssm = NULL;
    OpenAPI_mbs_session_id_t *mbs_session_id = __make_mbs_session_id(session, &ssm);
    /* The Associated Session ID and the NR RedCap UE information are those of a broadcast MBS Session (features MOCNS, REDCAP).
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.2.1. */
    bool is_broadcast = (session->session.service_type == MBS_SERVICE_TYPE_BROADCAST);
    OpenAPI_associated_session_id_t *associated_session_id =
        is_broadcast ? _associated_session_id_to_openapi(session->session.associated_session_id) : NULL;
    OpenAPI_nr_red_cap_ue_info_e nr_red_cap_ue_info =
        is_broadcast ? _mbs_session_nr_red_cap_to_openapi(session->session.nr_red_cap_ue_info)
                     : OpenAPI_nr_red_cap_ue_info_NULL;
    bool have_tmgi_req = session->session.tmgi_req;
    bool have_locn_dependent = session->session.location_dependent;
    bool have_tun_req = session->session.tunnel_req;
    bool have_any_ue_ind = session->session.any_ue_ind;
    bool have_contact_pcf_ind = (for_update && session->session.contact_pcf_ind); /* only in update */
    /* The Area Session Policy ID that the PCF assigned goes to the MB-SMF in the Create request of a location dependent MBS Session.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 6.2.6.2.4. */
    bool have_area_session_policy_id = (!for_update && session->session.location_dependent &&
                                        session->session.area_session_policy_id != NULL);
    int area_session_policy_id = have_area_session_policy_id ? *session->session.area_session_policy_id : 0;
    int tmgi_req = session->session.tmgi_req?1:0;
    int tun_req = session->session.tunnel_req?1:0;
    int locn_dependent = session->session.location_dependent?1:0;
    int any_ue_ind = session->session.any_ue_ind?1:0;
    int contact_pcf_ind = (for_update && session->session.contact_pcf_ind)?1:0; /* only in update */
    OpenAPI_mbs_session_activity_status_e activity_status = OpenAPI_mbs_session_activity_status_NULL;
    /* BUG FIX (found live, 2026-08-10): this derived the outgoing wire serviceType purely from
     * whether an SSM was present, ignoring session->session.service_type (the field the caller
     * actually sets via mb_smf_sc_mbs_session_set_service_type()/MBSMFMBSSession::setServiceType()).
     * Every real distribution session -- BROADCAST or MULTICAST alike -- carries an SSM (it's how
     * FLUTE/content delivery gets addressed), so this heuristic always evaluated true and every
     * MBS session was reported to the SMF as MULTICAST regardless of what was actually requested.
     * SMF's Namf_MBSBroadcast trigger (n4mb-handler.c) only fires "if the service type is
     * broadcast service" (TS 23.247 cl.7.3.1 step 2), so this silently skipped NGAP Broadcast
     * Session Setup for every broadcast service: PFCP/N4mb and FLUTE transmission completed
     * normally, but the gNB never created an MRB and content had no bearer to travel over.
     */
    OpenAPI_mbs_service_type_e service_type =
        session->session.service_type == MBS_SERVICE_TYPE_BROADCAST
            ? OpenAPI_mbs_service_type_BROADCAST : OpenAPI_mbs_service_type_MULTICAST;
    OpenAPI_mbs_service_area_t *mbs_service_area = NULL;
    char *dnn = session->session.dnn?ogs_strdup(session->session.dnn):NULL;
    OpenAPI_snssai_t *snssai = NULL;
    char *start_time = NULL;
    char *term_time = NULL;
    OpenAPI_mbs_service_info_t *mbs_service_info = NULL;
    OpenAPI_list_t *mbs_fsa_ids = NULL;
    /* The security context is that of a multicast MBS Session, which the MBSF gives the MB-SMF in the Create request where security protection is applied.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.2.1. */
    OpenAPI_mbs_security_context_t *mbs_security_ctx =
        is_broadcast ? NULL : _mbs_security_context_to_openapi(session->session.mbs_security_context);

    if (session->session.activity_status == MBS_SESSION_ACTIVITY_STATUS_ACTIVE)
        activity_status = OpenAPI_mbs_session_activity_status_ACTIVE;
    else if (session->session.activity_status == MBS_SESSION_ACTIVITY_STATUS_INACTIVE)
        activity_status = OpenAPI_mbs_session_activity_status_INACTIVE;

    if (session->session.mbs_service_area &&
        ogs_list_count(&session->session.mbs_service_area->ncgi_tais) +
                ogs_list_count(&session->session.mbs_service_area->tais) > 0
       ) {
        mbs_service_area = _mbs_service_area_to_openapi(session->session.mbs_service_area);
    }

    if (session->session.snssai) {
        char *sd_str = ogs_s_nssai_sd_to_string(session->session.snssai->sd);
        snssai = OpenAPI_snssai_create(session->session.snssai->sst, sd_str);
    }

    if (session->session.start_time) {
        start_time = ogs_sbi_gmtime_string(*session->session.start_time);
    }
    if (session->session.termination_time) {
        term_time = ogs_sbi_gmtime_string(*session->session.termination_time);
    }
    if (session->session.mbs_service_info) {
        mbs_service_info = _mbs_service_info_to_openapi(session->session.mbs_service_info);
    }

    if (ogs_list_count(&session->session.mbs_fsa_ids) > 0) {
        mbs_fsa_ids = _mbs_fsa_ids_to_openapi(&session->session.mbs_fsa_ids);
    }

    /* One argument per line, each named in a trailing comment, so a future field added to
       ExtMbsSession is caught at compile time (wrong argument count) rather than silently
       leaving the new field NULL/0 the way bypassing this constructor would -- see review on
       5G-MAG/rt-5gc-service-consumers#31 (this restores the constructor issue #33 removed;
       redMbsServArea being added between mbsServiceArea and extMbsServiceArea is the schema
       change that made the original positional call wrong in the first place). Every argument
       below not carrying a real value is deliberately NULL/false/0: the read-only fields the
       MB-SMF supplies, the deprecated activationTime, mbs_session_subsc (set by the caller
       after this returns), and the fields this builder does not populate. */
    ext_mbs_session = OpenAPI_ext_mbs_session_create(
        false,                /* is_mbs_session_id_null */
        mbs_session_id,       /* mbs_session_id */
        have_tmgi_req,        /* is_tmgi_alloc_req */
        tmgi_req,             /* tmgi_alloc_req */
        NULL,                 /* tmgi */
        NULL,                 /* expiration_time */
        service_type,         /* service_type */
        have_locn_dependent,  /* is_location_dependent */
        locn_dependent,       /* location_dependent */
        false,                /* is_area_session_id */
        0,                    /* area_session_id */
        have_tun_req,         /* is_ingress_tun_addr_req */
        tun_req,              /* ingress_tun_addr_req */
        NULL,                 /* ingress_tun_addr */
        ssm,                  /* ssm */
        false,                /* is_mbs_service_area_null */
        mbs_service_area,     /* mbs_service_area */
        NULL,                 /* ext_mbs_service_area: for N33 only, refused above */
        false,                /* is_red_mbs_serv_area_null */
        NULL,                 /* red_mbs_serv_area, set by the MB-SMF in its response */
        NULL,                 /* ext_red_mbs_serv_area, set by the MB-SMF in its response */
        dnn,                  /* dnn */
        snssai,               /* snssai */
        NULL,                 /* activation_time */
        start_time,           /* start_time */
        term_time,            /* termination_time */
        mbs_service_info,     /* mbs_serv_info */
        NULL,                 /* mbs_session_subsc */
        activity_status,      /* activity_status */
        have_any_ue_ind,      /* is_any_ue_ind */
        any_ue_ind,           /* any_ue_ind */
        mbs_fsa_ids,          /* mbs_fsa_id_list */
        associated_session_id, /* associated_session_id */
        nr_red_cap_ue_info,   /* nr_red_cap_ue_info */
        mbs_security_ctx,     /* mbs_security_context */
        have_contact_pcf_ind, /* is_contact_pcf_ind */
        contact_pcf_ind,      /* contact_pcf_ind */
        have_area_session_policy_id, /* is_area_session_policy_id */
        area_session_policy_id /* area_session_policy_id */);
    if (!ext_mbs_session) {
        ogs_error("Failed to allocate ExtMbsSession");
        return NULL;
    }

    return ext_mbs_session;
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
