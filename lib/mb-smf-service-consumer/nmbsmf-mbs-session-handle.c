/*
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2025 British Broadcasting Corporation
 * Author(s): David Waring <david.waring2@bbc.co.uk>
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#define _DEFAULT_SOURCE     /* See feature_test_macros(7) */
#define _XOPEN_SOURCE       /* See feature_test_macros(7) */
#include <ctype.h>
#include <stdint.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netdb.h>
#include <time.h>

#include "ogs-core.h"
#include "ogs-sbi.h"
#include "openapi/model/status_subscribe_rsp_data.h"

#include "context.h"
#include "log.h"
#include "priv_mbs-service-area.h"
#include "priv_mbs-session.h"
#include "priv_mbs-status-subscription.h"
#include "priv_ssm-addr.h"
#include "priv_tmgi.h"

#include "binding-indication.h"
#include "nmbsmf-mbs-session-handle.h"

/* A NID is 11 hexadecimal digits (44 bits) */
static bool __nid_from_string(const char *str, uint64_t *nid)
{
    size_t i;

    if (!str || strlen(str) != 11) return false;
    for (i = 0; i < 11; i++) {
        if (!isxdigit((unsigned char)str[i])) return false;
    }
    *nid = ogs_uint64_from_string_hexadecimal((char*)str) & 0xFFFFFFFFFFFULL;
    return true;
}

int _nmbsmf_mbs_session_parse(ogs_sbi_message_t *message, _priv_mbs_session_t *sess)
{
    ogs_assert(sess);
    ogs_assert(message);

    if (message->http.location) {
        int rv;
        ogs_sbi_header_t header;
        ogs_sbi_message_t msg;
        memset(&header, 0, sizeof(header));
        header.uri = message->http.location;
        rv = ogs_sbi_parse_header(&msg, &header);
        if (rv != OGS_OK) {
            ogs_error("Cannot parse http.location [%s]", message->http.location);
            return OGS_ERROR;
        }
        if (!msg.h.resource.component[1]) {
            ogs_error("No MBS Session resource id in http.location [%s]", message->http.location);
            return OGS_ERROR;
        }
        sess->id = ogs_strdup(msg.h.resource.component[1]);
        ogs_sbi_message_free(&msg);
        ogs_sbi_header_free(&header);

        /* The Binding Indication of the response that created the session is for the session, and what an earlier MB-SMF gave is dropped.
         * Basis: 3GPP TS 29.500 V19.7.1, clauses 6.12.1 and 6.12.2. */
        _binding_indication_keep(&sess->routing_binding, message, NULL, true);
    } else {
        ogs_error("No Location header found in the Create response, unable to determine MBS Session identifier");
        return OGS_ERROR;
    }

    OpenAPI_create_rsp_data_t *create_rsp_data = message->CreateRspData;
    if (!create_rsp_data) {
        ogs_error("CreateRspData object not found in response");
        return OGS_ERROR;
    }

    OpenAPI_ext_mbs_session_t *mbs_session = create_rsp_data->mbs_session;
    if (!mbs_session) {
        ogs_error("CreateRspData object does not contain the expected mbsSession object");
        return OGS_ERROR;
    }

    if (sess->session.tunnel_req) {
        if (!mbs_session->ingress_tun_addr) {
            ogs_error("Ingress tunnel requested but no tunnel information in the response from the MB-SMF");
            return OGS_ERROR;
        }
        if (sess->session.mb_upf_udp_tunnel) {
            ogs_freeaddrinfo(sess->session.mb_upf_udp_tunnel);
            sess->session.mb_upf_udp_tunnel = NULL;
        }
        OpenAPI_lnode_t *node;
        OpenAPI_list_for_each(mbs_session->ingress_tun_addr, node) {
            OpenAPI_tunnel_address_t *tun_addr = (OpenAPI_tunnel_address_t*)node->data;
            if (tun_addr) {
                if (tun_addr->ipv4_addr) {
                    ogs_addaddrinfo(&sess->session.mb_upf_udp_tunnel, AF_INET, tun_addr->ipv4_addr, tun_addr->port_number,
                                    AI_NUMERICHOST|AI_ADDRCONFIG);
                } else if (tun_addr->ipv6_addr) {
                    ogs_addaddrinfo(&sess->session.mb_upf_udp_tunnel, AF_INET6, tun_addr->ipv6_addr, tun_addr->port_number,
                                    AI_NUMERICHOST|AI_ADDRCONFIG);
                } else {
                    ogs_error("No address specified in TunnelAddress");
                }
            }
        }
    }

    if (sess->session.tmgi_req) {
        if (!mbs_session->tmgi || !mbs_session->expiration_time) {
            ogs_error("TMGI requested but no TMGI and/or expiry time in the response from the MB-SMF");
            return OGS_ERROR;
        }
        /* create new TMGI */
        _priv_tmgi_t *tmgi = _tmgi_create(NULL, NULL);
        _tmgi_set_mbs_service_id(tmgi, mbs_session->tmgi->mbs_service_id);
        _tmgi_set_plmn(tmgi, atoi(mbs_session->tmgi->plmn_id->mcc), atoi(mbs_session->tmgi->plmn_id->mnc));

        if (mbs_session->expiration_time) {
            ogs_time_t exp_time;
            if (!ogs_sbi_time_from_string(&exp_time, mbs_session->expiration_time)) {
                ogs_error("MBS Session TMGI expiry time has a bad timestamp: %s", mbs_session->expiration_time);
                _context_remove_tmgi(tmgi);
                return OGS_ERROR;
            }
            _tmgi_set_expiry_time(tmgi, ogs_time_to_sec(exp_time));
        }

        _tmgi_replace_sbi_object(tmgi, sess->sbi_object);

        sess->session.tmgi = _priv_tmgi_to_public(tmgi);
    }

    /* The MB-SMF answers with the Area Session ID of a location dependent session: it names that part of the session later.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.2.1. */
    if (sess->session.location_dependent) {
        if (!mbs_session->is_area_session_id || mbs_session->area_session_id < 0 ||
                mbs_session->area_session_id > UINT16_MAX) {
            ogs_error("Location dependent MBS Session created but no valid areaSessionId in the response from the MB-SMF");
            return OGS_ERROR;
        }
        if (!sess->session.area_session_id) {
            sess->session.area_session_id = ogs_calloc(1, sizeof(*sess->session.area_session_id));
        }
        *sess->session.area_session_id = (uint16_t)mbs_session->area_session_id;
    }

    if (mbs_session->mbs_session_id->ssm && mbs_session->mbs_session_id->ssm->source_ip_addr &&
            mbs_session->mbs_session_id->ssm->dest_ip_addr) {
        ogs_sockaddr_t *addr = NULL;
        if (!sess->session.ssm) {
            sess->session.ssm = ogs_calloc(1, sizeof(*sess->session.ssm));
        }
        if (mbs_session->mbs_session_id->ssm->source_ip_addr->ipv4_addr &&
                mbs_session->mbs_session_id->ssm->dest_ip_addr->ipv4_addr) {
            sess->session.ssm->family = AF_INET;
            ogs_getaddrinfo(&addr, AF_INET, mbs_session->mbs_session_id->ssm->source_ip_addr->ipv4_addr, 0, 0);
            sess->session.ssm->source.ipv4 = addr->sin.sin_addr;
            ogs_freeaddrinfo(addr);
            addr = NULL;
            ogs_getaddrinfo(&addr, AF_INET, mbs_session->mbs_session_id->ssm->dest_ip_addr->ipv4_addr, 0, 0);
            sess->session.ssm->dest_mc.ipv4 = addr->sin.sin_addr;
            ogs_freeaddrinfo(addr);
        } else if (mbs_session->mbs_session_id->ssm->source_ip_addr->ipv6_addr &&
                mbs_session->mbs_session_id->ssm->dest_ip_addr->ipv6_addr) {
            sess->session.ssm->family = AF_INET6;
            ogs_getaddrinfo(&addr, AF_INET6, mbs_session->mbs_session_id->ssm->source_ip_addr->ipv6_addr, 0, 0);
            memcpy(&sess->session.ssm->source.ipv6, &addr->sin6.sin6_addr, sizeof(sess->session.ssm->source.ipv6));
            ogs_freeaddrinfo(addr);
            addr = NULL;
            ogs_getaddrinfo(&addr, AF_INET6, mbs_session->mbs_session_id->ssm->dest_ip_addr->ipv6_addr, 0, 0);
            memcpy(&sess->session.ssm->dest_mc.ipv6, &addr->sin6.sin6_addr, sizeof(sess->session.ssm->dest_mc.ipv6));
            ogs_freeaddrinfo(addr);
        } else {
            ogs_warn("Unable to extract SSM details from the MbsSession");
        }
    }

    /* The NID of an SNPN that the MB-SMF gives in the MBS Session ID is kept with the session.
     * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.1. */
    if (mbs_session->mbs_session_id->nid) {
        uint64_t nid;

        if (__nid_from_string(mbs_session->mbs_session_id->nid, &nid)) {
            if (!sess->session.nid) sess->session.nid = ogs_calloc(1, sizeof(*sess->session.nid));
            *sess->session.nid = nid;
        } else {
            ogs_warn("MBS Session ID of the MB-SMF holds a NID that is not 11 hexadecimal digits: %s",
                     mbs_session->mbs_session_id->nid);
        }
    }

    /* Only the features that the MB-SMF confirms in its response are used afterwards.
     * Basis: 3GPP TS 29.500 V19.7.1, clause 6.6.2. */
    sess->session.supported_features = 0;
    if (create_rsp_data->supported_features) {
        char *end = NULL;
        unsigned long features = strtoul(create_rsp_data->supported_features, &end, 16);
        if (end && !*end && end != create_rsp_data->supported_features) {
            sess->session.supported_features = (uint32_t)(features & (MB_SMF_SC_FEATURE_MOCNS | MB_SMF_SC_FEATURE_REDCAP));
        } else {
            ogs_warn("Create response of the MB-SMF holds a supportedFeatures that is not hexadecimal: %s",
                     create_rsp_data->supported_features);
        }
    }

    /* TS 29.532 V18.6.0 clause 5.3.2.2.1, step 2a: where the MB-SMF cannot cover the requested MBS
     * service area it reduces it and reports the part it did create in redMbsServArea. This is kept
     * apart from the requested mbs_service_area, which stays as the consumer set it, because
     * overwriting that would make the next PATCH diff read as a request to restore the area the
     * MB-SMF has just declined to serve. */
    _mbs_service_area_free(sess->session.red_mbs_service_area);
    sess->session.red_mbs_service_area = _mbs_service_area_from_openapi(mbs_session->red_mbs_serv_area);

    _mbs_session_public_copy(&sess->previous_session, &sess->session);

    OpenAPI_mbs_session_event_report_list_t *event_list = create_rsp_data->event_list;
    if (event_list && event_list->event_report_list) {
        /* process the events and trigger local notification events for each one */
        _priv_mbs_status_subscription_t *subsc = _mbs_session_find_subscription(sess, event_list->notify_correlation_id);
        _nmbsmf_mbs_session_subscription_report_list_handler(subsc, event_list->event_report_list);
    }

    return OGS_OK;
}

void _nmbsmf_mbs_session_delete_response(_priv_mbs_session_t *sess, ogs_sbi_message_t *message, ogs_sbi_response_t *response)
{
    if (!sess || !message || !response) return;

    /* Tell application that the MBS Session was deleted */
    _mbs_session_do_deleted_callback(sess);

    /* An AF may follow the release of an MBS Session with the de-allocation of its TMGI, which the session asks for.
     * Basis: 3GPP TS 23.247 V19.3.0, clause 7.1.1.4; 3GPP TS 29.532 V19.3.0, clause 5.2.2.3.1. */
    if (sess->session.deallocate_tmgi_on_delete && sess->session.tmgi && response->status >= 200 && response->status < 300) {
        _priv_tmgi_t *tmgi = _priv_tmgi_from_public(sess->session.tmgi);
        if (sess->session.tmgi_req) {
            /* The session owns the TMGI and frees it with itself: the context keeps it until the MB-SMF has answered. */
            tmgi->release_after_deallocate = true;
            sess->session.tmgi = NULL;
        }
        _tmgi_send_deallocate(tmgi);
    }

    /* Remove session from context */
    _context_remove_mbs_session(sess);
}

void _nmbsmf_mbs_session_patch_response(_priv_mbs_session_t *sess, ogs_sbi_message_t *message, ogs_sbi_response_t *response)
{
    if (!sess || !message || !response) return;

    if (message->res_status >= 200 && message->res_status <= 299) {
        /* patch success, update copy */

        /* A Binding Indication in the response replaces the one held for the session; without one it has not changed.
         * Basis: 3GPP TS 29.500 V19.7.1, clauses 6.12.1 and 6.12.2. */
        _binding_indication_keep(&sess->routing_binding, message, response, false);

        /* TS 29.532 V18.6.0 clause 5.3.2.3.1, step 2b: an MB-SMF that cannot cover the MBS service
         * area an Update asked for answers 200 OK with a representation of the updated session
         * carrying the part it did keep. A success with no representation, the 204 of step 2a,
         * says nothing about the area either way and leaves what is already recorded alone. */
        if (message->UpdateRspData && message->UpdateRspData->mbs_session) {
            _mbs_service_area_free(sess->session.red_mbs_service_area);
            sess->session.red_mbs_service_area =
                _mbs_service_area_from_openapi(message->UpdateRspData->mbs_session->red_mbs_serv_area);
        }

        /* The indication that the PCF has to be contacted is for the update that carried it: it is spent once the MB-SMF accepted it. */
        sess->session.contact_pcf_ind = false;
        _mbs_session_public_copy(&sess->previous_session, &sess->session);
    } else if (message->res_status <= 199 || (message->res_status >= 300 && message->res_status <= 399)) {
        /* no change */
    } else if (message->res_status >= 400) {
        /* error, revert changes */
        if (sess->previous_session) {
            mb_smf_sc_mbs_session_t *dst = &sess->session;
            _mbs_session_public_copy(&dst, sess->previous_session);
        }
        /* Reported as the failure it is, with the MB-SMF's account of it. Reporting it through the
           success callback told the application the update had been applied when the MB-SMF had
           refused it, so the application kept a session the MB-SMF does not have. */
        _mbs_session_do_update_error_callback(sess, message->ProblemDetails);
        return;
    }

    /* callback to notify application of a change to MBS Session */
    _mbs_session_do_updated_callback(sess);
}

ogs_sbi_response_t *_nmbsmf_mbs_session_status_notify_response(ogs_sbi_message_t *message)
{
    /* The notification receiver acknowledges a StatusNotify POST with 204 No Content, not 200 OK.
     * Basis: 3GPP TS 29.532 V19.3.0, clause 6.2.5.2.3.1, Table 6.2.5.2.3.1-2. */
    return ogs_sbi_build_response(message, OGS_SBI_HTTP_STATUS_NO_CONTENT);
}

int _nmbsmf_mbs_session_subscription_report_list_handler(_priv_mbs_status_subscription_t *subsc,
                                                         OpenAPI_list_t *event_report_list)
{
    if (!subsc || !subsc->callback || !event_report_list) return 0;

    OpenAPI_lnode_t *node = NULL;
    OpenAPI_list_for_each(event_report_list, node) {
        OpenAPI_mbs_session_event_report_t *report = (OpenAPI_mbs_session_event_report_t*)node->data;
        /* Parse event time. A report without timeStamp is valid and is given the time it arrived.
         * Basis: 3GPP TS 29.571 V19.8.0, clause 5.9.4.10. */
        struct tm report_tm = {};
        time_t event_time = time(NULL);
        if (report->time_stamp) {
            char *rest = ogs_strptime(report->time_stamp, "%Y-%m-%dT%H:%M:%SZ", &report_tm);
            if (!rest || rest[0]) {
                ogs_warn("Received notification from MB-SMF with bad timestamp: %s", report->time_stamp);
                continue;
            }
            event_time = ogs_mktime(&report_tm);
        }

        /* Build a notification result to send to the app callback */
        mb_smf_sc_mbs_status_notification_result_t notification = {
            .mbs_session = _priv_mbs_session_to_public(subsc->session),
            .correlation_id = subsc->correlation_id,
            .event_time = event_time
        };

        /* Add event specific results to notification result */
        switch (report->event_type) {
        case OpenAPI_mbs_session_event_type_MBS_REL_TMGI_EXPIRY:
            notification.event_type = MBS_SESSION_EVENT_MBS_REL_TMGI_EXPIRY;
            notification.event_type_name = (char*)"MBS_REL_TMGI_EXPIRY";
            break;
        case OpenAPI_mbs_session_event_type_BROADCAST_DELIVERY_STATUS:
            notification.event_type = MBS_SESSION_EVENT_BROADCAST_DELIVERY_STATUS;
            notification.event_type_name = (char*)"BROADCAST_DELIVERY_STATUS";
            switch (report->broadcast_del_status) {
            case OpenAPI_broadcast_delivery_status_STARTED:
                notification.broadcast_delivery_status = BROADCAST_DELIVERY_STARTED;
                break;
            case OpenAPI_broadcast_delivery_status_TERMINATED:
                notification.broadcast_delivery_status = BROADCAST_DELIVERY_TERMINATED;
                break;
            default:
                break;
            }
            break;
        case OpenAPI_mbs_session_event_type_INGRESS_TUNNEL_ADD_CHANGE:
        {
            OpenAPI_lnode_t *node2;
            notification.event_type = MBS_SESSION_EVENT_INGRESS_TUNNEL_ADD_CHANGE;
            notification.event_type_name = (char*)"INGRESS_TUNNEL_ADD_CHANGE";
            OpenAPI_list_for_each(report->ingress_tun_addr_info->ingress_tun_addr, node2) {
                OpenAPI_tunnel_address_t *tun_addr = (OpenAPI_tunnel_address_t*)node2->data;
                mb_smf_sc_mbs_status_notification_ingress_tunnel_addr_t *notif_tun_addr =
                        (mb_smf_sc_mbs_status_notification_ingress_tunnel_addr_t*)ogs_calloc(1,
                                sizeof(mb_smf_sc_mbs_status_notification_ingress_tunnel_addr_t));
                struct in_addr *ipv4 = NULL;
                if (tun_addr->ipv4_addr) {
                    ipv4 = (struct in_addr*)ogs_calloc(1, sizeof(*ipv4));
                    if (inet_pton(AF_INET, tun_addr->ipv4_addr, (void*)ipv4) != 1) {
                        ogs_warn("Received INGRESS_TUNNEL_ADD_CHANGE notification from MB-SMF with bad IPv4 address: %s",
                                 tun_addr->ipv4_addr);
                        ogs_free(ipv4);
                        ipv4 = NULL;
                    }
                }
                notif_tun_addr->ipv4 = ipv4;

                struct in6_addr *ipv6 = NULL;
                if (tun_addr->ipv6_addr) {
                    ipv6 = (struct in6_addr*)ogs_calloc(1, sizeof(*ipv6));
                    if (inet_pton(AF_INET6, tun_addr->ipv6_addr, (void*)ipv6) != 1) {
                        ogs_warn("Received INGRESS_TUNNEL_ADD_CHANGE notification from MB-SMF with bad IPv6 address: %s",
                                 tun_addr->ipv6_addr);
                        ogs_free(ipv6);
                        ipv6 = NULL;
                    }
                }
                notif_tun_addr->ipv6 = ipv6;

                notif_tun_addr->port = tun_addr->port_number;

                ogs_list_add(&notification.ingress_tunnel_add_change, notif_tun_addr);
            }
            break;
        }
        default:
            break;
        }

        if (subsc->flags & notification.event_type) {
            subsc->callback(&notification, subsc->callback_data);
        }

        /* Free memory allocated for the notification */
        if (notification.event_type & MBS_SESSION_EVENT_INGRESS_TUNNEL_ADD_CHANGE) {
            mb_smf_sc_mbs_status_notification_ingress_tunnel_addr_t *ita, *ita_next;
            ogs_list_for_each_safe(&notification.ingress_tunnel_add_change, ita_next, ita) {
                if (ita->ipv4) ogs_free(ita->ipv4);
                if (ita->ipv6) ogs_free(ita->ipv6);
                ogs_list_remove(&notification.ingress_tunnel_add_change, ita);
                ogs_free(ita);
            }
        }
    }
    return 1;
}

/* The Location of an answer: the parsed one or, when only the header of the answer was parsed, the one in its HTTP headers */
static const char *__location_of(const ogs_sbi_message_t *message, const ogs_sbi_response_t *response)
{
    ogs_hash_index_t *hi;

    if (message && message->http.location) return message->http.location;
    if (!response || !response->http.headers) return NULL;
    for (hi = ogs_hash_first(response->http.headers); hi; hi = ogs_hash_next(hi)) {
        if (!ogs_strcasecmp(ogs_hash_this_key(hi), OGS_SBI_LOCATION)) return ogs_hash_this_val(hi);
    }
    return NULL;
}

void _nmbsmf_mbs_session_subscription_response(_priv_mbs_session_t *sess, ogs_sbi_message_t *message, ogs_sbi_response_t *response)
{
    if (!sess || !message || !response) return;

    cJSON *json = cJSON_Parse(response->http.content);
    bool error = false;

    if (!json) {
        ogs_error("Response from MB-SMF, to subscription creation, is not valid JSON");
        error = true;
    } else {
        if (response->status >= 200 && response->status < 300) {
            OpenAPI_status_subscribe_rsp_data_t *status_subscribe_rsp_data = OpenAPI_status_subscribe_rsp_data_parseFromJSON(json);
            if (!status_subscribe_rsp_data) {
                ogs_error("Response from MB-SMF, to subscription creation, is not a valid StatusSubscribeRspData");
                error = true;
            } else {
                _priv_mbs_status_subscription_t *subsc = _mbs_session_find_subscription(sess,
                                                                status_subscribe_rsp_data->subscription->notify_correlation_id);
                if (!subsc) {
                    ogs_error("Could not find matching subscription for response from MB-SMF to subscription creation");
                    error = true;
                } else if (!__location_of(message, response)) {
                    /* Without the Location there is no identifier to address the subscription by.
                     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.6.2. */
                    ogs_error("Response from MB-SMF, to subscription creation, has no Location header");
                    error = true;
                } else {
                    /* Set the resource id: the Location is in the headers of the response when the event loop parsed no more of it */
                    const char *subsc_uri = __location_of(message, response);
                    char *location = subsc_uri ? strrchr(subsc_uri, '/') : NULL;
                    if (subsc->id) ogs_free(subsc->id);
                    if (location) {
                        subsc->id = ogs_sbi_url_decode(location+1);
                    } else if (subsc_uri) {
                        subsc->id = ogs_sbi_url_decode(subsc_uri);
                    } else {
                        subsc->id = NULL;
                    }

                    /* The Binding Indication of the response that created the subscription is for the subscription.
                     * Basis: 3GPP TS 29.500 V19.7.1, clauses 6.12.1 and 6.12.2. */
                    _binding_indication_keep(&subsc->routing_binding, message, response, true);

                    /* move from new_subscriptions to established subscriptions */
                    _priv_mbs_status_subscription_t *node;
                    ogs_list_for_each(&sess->new_subscriptions, node) {
                        if (node == subsc) {
                            ogs_list_remove(&sess->new_subscriptions, subsc);
                            if (!sess->active_subscriptions) sess->active_subscriptions = ogs_hash_make();
                            ogs_hash_set(sess->active_subscriptions, subsc->id, OGS_HASH_KEY_STRING, subsc);
                            break;
                        }
                    }

                    /* send notifications, if the answer has event reports (the list is optional)
                     * Basis: 3GPP TS 29.532 V19.3.0, clause 5.3.2.6.2. */
                    if (status_subscribe_rsp_data->event_list) {
                        _nmbsmf_mbs_session_subscription_report_list_handler(subsc,
                                                                             status_subscribe_rsp_data->event_list->event_report_list);
                    }
                }
            }
        } else {
            error = true;
        }
    }

    if (error) {
        /* TODO: What do we do on error?
         *       1. Re-mark subscription for another attempt?
         *          - max retries?
         *       2. Add a callback to tell the app the subscription failed?
         *          - delete subscription object?
         *          - move to a list of failed subscriptions?
         */
    }
}

void _nmbsmf_mbs_session_subscription_patch_response(_priv_mbs_session_t *sess, const char *subscription_id, ogs_sbi_response_t *response)
{
    _priv_mbs_status_subscription_t *subsc;

    if (!sess || !subscription_id || !response) return;
    if (response->status < 200 || response->status > 299) return;

    subsc = _mbs_session_find_active_subscription(sess, subscription_id);
    if (!subsc) return;

    /* A Binding Indication in the response that updated the subscription replaces the one held for it; without one it has not changed.
     * Basis: 3GPP TS 29.500 V19.7.1, clauses 6.12.1 and 6.12.2. */
    _binding_indication_keep(&subsc->routing_binding, NULL, response, false);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
