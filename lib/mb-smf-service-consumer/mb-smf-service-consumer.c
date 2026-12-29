/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2025 British Broadcasting Corporation
 * Author(s): David Waring <david.waring2@bbc.co.uk>
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */

/* Open5GS includes */
#include "ogs-core.h"
#include "ogs-proto.h"
#include "ogs-sbi.h"
#include "openapi/model/status_notify_req_data.h"

/* Library includes */
#include "macros.h"
#include "context.h"
#include "log.h"
#include "nmbsmf-mbs-context-handle.h"
#include "nmbsmf-mbs-session-build.h"
#include "nmbsmf-mbs-session-handle.h"
#include "nmbsmf-tmgi-handle.h"
#include "mbs-area-select.h"
#include "nnrf-disc-handle.h"
#include "priv_mbs-context.h"

/* Header for this implementation */
#include "mb-smf-service-consumer.h"

static int __upgrade_to_full_response_parse(ogs_sbi_message_t *message, ogs_sbi_response_t *response);
static bool __process_mbs_context_response(ogs_sbi_xact_t *xact, ogs_sbi_response_t *response, _priv_mbs_context_t *context);

// service consumer lifecycle
MB_SMF_CLIENT_API bool mb_smf_sc_parse_config(const char *mb_smf_client_sect)
{
    _context_new();
    _log_init();

    _context_parse_config(mb_smf_client_sect);

    return false;
}

MB_SMF_CLIENT_API void mb_smf_sc_terminate(void)
{
    _tidy_fixed_notification_server();
    _mbs_context_free_all();
    _context_destroy();
}

MB_SMF_CLIENT_API bool mb_smf_sc_process_event(ogs_event_t *e)
{
    ogs_sbi_xact_t *xact = NULL;
    ogs_sbi_response_t *response = NULL;
    _ref_count_sbi_object_t *sbi_object = NULL;
    _priv_tmgi_t *unanswered_tmgi = NULL; /* handed over by an MBS Session, no answer for it is to come: freed once the transaction is gone */

    if (!e) return false;

    {
        const char *evt_name = mb_smf_sc_event_get_name(e);
        if (evt_name) {
            ogs_debug("Processing event %p [%s]", e, evt_name);
        } else {
            ogs_debug("Processing event %p (event name not known)", e);
        }
    }

    switch (e->id) {
    case OGS_EVENT_SBI_SERVER:
    {
        /* possible notification */
        ogs_sbi_request_t *request = e->sbi.request;
        if (!request) return false;

        ogs_pool_id_t stream_id = OGS_POINTER_TO_UINT(e->sbi.data);
        ogs_sbi_stream_t *stream = ogs_sbi_stream_find_by_id(stream_id);
        if (!stream) return false;

        ogs_sbi_server_t *server = ogs_sbi_server_from_stream(stream);
        if (!server) return false;

        if (!_context_is_notification_server(server)) return false;

        ogs_sbi_message_t message;
        if (ogs_sbi_parse_header(&message, &request->h) != OGS_OK) return false;

        if (!message.http.content_type || strcmp(message.http.content_type, OGS_SBI_CONTENT_JSON_TYPE)) {
            ogs_warn("Received notification from MB-SMF of wrong Content-Type: %s", message.http.content_type);
            ogs_sbi_server_send_error(stream, OGS_SBI_HTTP_STATUS_BAD_REQUEST, &message, "Bad Request", "Unsupported Content-Type", "INVALID_MSG_FORMAT");
            break;
        }

        if (!message.h.method || strcmp(message.h.method, OGS_SBI_HTTP_METHOD_POST)) {
            ogs_warn("Received notification from MB-SMF with wrong HTTP method: %s", message.h.method);
            ogs_sbi_server_send_error(stream, OGS_SBI_HTTP_STATUS_METHOD_NOT_ALLOWED, &message, "Method Not Allowed", "Unsupported HTTP method", NULL);
            break;
        }

        cJSON *json = cJSON_Parse(request->http.content);
        if (!json) {
            ogs_warn("Received notification from MB-SMF with malformed body");
            ogs_debug("malformed body:\n%s", request->http.content);
            ogs_sbi_server_send_error(stream, OGS_SBI_HTTP_STATUS_BAD_REQUEST, &message, "Bad Request", "Unsupported Content-Type", "INVALID_MSG_FORMAT");
            break;
        }

        OpenAPI_status_notify_req_data_t *notif_req = OpenAPI_status_notify_req_data_parseFromJSON(json);
        if (!notif_req) {
            ogs_warn("Received notification from MB-SMF with malformed body");
            ogs_debug("JSON not StatusNotifyReqData:\n%s", request->http.content);
            ogs_sbi_server_send_error(stream, OGS_SBI_HTTP_STATUS_BAD_REQUEST, &message, "Bad Request", "Unsupported Content-Type", "INVALID_MSG_FORMAT");
            break;
        }

        _priv_mbs_status_subscription_t *subsc = _context_find_subscription(server, request->h.uri);
        _nmbsmf_mbs_session_subscription_report_list_handler(subsc, notif_req->event_list->event_report_list);

        response = _nmbsmf_mbs_session_status_notify_response(&message);
        ogs_sbi_server_send_response(stream, response);

        ogs_sbi_message_free(&message);

        break;
    }
    case OGS_EVENT_SBI_CLIENT:
    {
        response = e->sbi.response;

        ogs_pool_id_t xact_id = OGS_POINTER_TO_UINT(e->sbi.data);
        if (xact_id < OGS_MIN_POOL_ID || xact_id > OGS_MAX_POOL_ID) return false;

        xact = ogs_sbi_xact_find_by_id(xact_id);
        if (!xact) return false;

        _priv_mbs_context_t *mbs_context = _mbs_context_from_sbi_object(xact->sbi_object);
        if (mbs_context) {
            /* An answer to a request of an MBS session context. The callback may free the context, so hold its object. */
            sbi_object = _ref_count_sbi_object_ref(mbs_context->sbi_object);
            if (__process_mbs_context_response(xact, response, mbs_context)) xact = NULL; /* discovery goes on with it */
            if (response) ogs_sbi_response_free(response);
            break;
        }

        _priv_mbs_session_t *sess = _context_sbi_object_to_session(xact->sbi_object);
        _priv_tmgi_t *tmgi = _context_sbi_object_to_tmgi(xact->sbi_object);
        if (!sess && !tmgi) return false;

        /* This is one of ours, handle it */

        if (sess) ogs_debug("Client response for session [%p (%p)]", sess, _priv_mbs_session_to_public(sess));
        if (tmgi) ogs_debug("Client response for tmgi [%p (%p)]", tmgi, _priv_tmgi_to_public(tmgi));

        ogs_sbi_message_t message = {};

        switch (xact->service_name) {
        case OpenAPI_service_name_nmbsmf_tmgi:
            /* response to MB-SMF TMGI API request or discovery */
            if (ogs_sbi_parse_response(&message, response) != OGS_OK) {
                ogs_error("Failed to parse response from client response for MB-SMF TMGI transaction");
                if (tmgi->callback) {
                    tmgi->callback(_priv_tmgi_to_public(tmgi), OGS_ERROR, NULL, tmgi->callback_data);
                }
                if (tmgi->release_after_deallocate) unanswered_tmgi = tmgi;
                ogs_sbi_message_free(&message);
                break;
            }

            SWITCH(message.h.service.name)
            CASE(OpenAPI_service_name_ToString(OpenAPI_service_name_nnrf_disc))
                /* The TMGI of an MBS service area is allocated by the MB-SMF that covers the whole area, as for the create of a session.
                   Basis: 3GPP TS 23.247 V19.3.0, clause 7.1.1.2. */
                _mbs_area_select_e tmgi_area_outcome = MBS_AREA_SELECT_ONE;
                const mb_smf_sc_mbs_service_area_t *tmgi_area = _mbs_area_for_selection(xact, tmgi ? tmgi->mbs_service_area : NULL);
                int tmgi_discovered = tmgi_area ? _nnrf_disc_handle_for_area(xact, &message, response, tmgi_area, &tmgi_area_outcome,
                                                                              &tmgi->tmgi.area_groups)
                                                : _nnrf_disc_handle(xact, &message, response);
                if (tmgi_discovered == OGS_OK) {
                    xact = NULL;
                } else if (tmgi->callback) {
                    /* No MB-SMF was found, so the TMGI request was never sent; an area that they cannot cover is refused with the cause. */
                    OpenAPI_problem_details_t *refusal = tmgi_area ? _mbs_area_refusal(tmgi_area_outcome) : NULL;
                    tmgi->callback(_priv_tmgi_to_public(tmgi), OGS_ERROR, refusal, tmgi->callback_data);
                    if (refusal) OpenAPI_problem_details_free(refusal);
                }
                if (xact && tmgi->release_after_deallocate) unanswered_tmgi = tmgi;
                break;
            CASE(OGS_SBI_SERVICE_NAME_NMBSMF_TMGI)
                /* process response to TMGI request */
                SWITCH (message.h.method)
                CASE(OGS_SBI_HTTP_METHOD_POST)
                    _nmbsmf_tmgi_allocated(xact, &message);
                    break;
                CASE(OGS_SBI_HTTP_METHOD_DELETE)
                    sbi_object = _ref_count_sbi_object_ref(tmgi->sbi_object);
                    _nmbsmf_tmgi_deallocated(xact, &message);
                    break;
                DEFAULT
                    break;
                END
                break;
            DEFAULT
                break;
            END
            break;
        case OpenAPI_service_name_nmbsmf_mbssession:
            /* response to MB-SMF MBS SESSION API request or discovery */
            if (ogs_sbi_parse_header(&message, &response->h) != OGS_OK) {
                ogs_error("Failed to parse header from client response for MB-SMF MBS Session transaction");
                _mbs_session_do_create_error_callback(sess, message.ProblemDetails); // don't know if this is a create or update
                ogs_sbi_message_free(&message);
                break;
            }
            SWITCH(message.h.service.name)
            CASE(OpenAPI_service_name_ToString(OpenAPI_service_name_nnrf_disc))
                /* The create of a session with an MBS service area goes to the MB-SMF that covers the whole area. */
                _mbs_area_select_e area_outcome = MBS_AREA_SELECT_ONE;
                const mb_smf_sc_mbs_service_area_t *select_area = _mbs_area_for_selection(xact, sess ? sess->session.mbs_service_area : NULL);
                int discovered = select_area ? _nnrf_disc_handle_for_area(xact, &message, response, select_area, &area_outcome,
                                                                           sess ? &sess->session.area_groups : NULL)
                                             : _nnrf_disc_handle(xact, &message, response);
                if (discovered == OGS_OK) {
                    xact = NULL;
                } else {
                    /* Discovery found no MB-SMF, so the request waiting on it was never sent. The
                       transaction is removed below, and without a callback here the caller waited for a
                       response that could not arrive: an MBS User Data Ingest Session created before the
                       MB-SMF had registered with the NRF was never answered, and kept its MBS Session IDs.
                       Only the session's own create and update have a callback to report through: a POST to
                       the collection, and a PATCH on the session. A subscription request travels with the
                       create, and reporting its failure as the session's own made the session fail twice. */
                    const char *method = xact->request ? xact->request->h.method : NULL;
                    const char *c1 = xact->request ? xact->request->h.resource.component[1] : NULL;
                    const char *c2 = xact->request ? xact->request->h.resource.component[2] : NULL;
                    if (method && !strcmp(method, OGS_SBI_HTTP_METHOD_POST) && !c1) {
                        ogs_error("No MB-SMF found; reporting the MBS Session create as failed");
                        /* An area that the MB-SMFs cannot cover is refused with the reason, as the problem details of a 403. */
                        OpenAPI_problem_details_t *refusal = select_area ? _mbs_area_refusal(area_outcome) : NULL;
                        _mbs_session_do_create_error_callback(sess, refusal);
                        if (refusal) OpenAPI_problem_details_free(refusal);
                    } else if (method && !strcmp(method, OGS_SBI_HTTP_METHOD_PATCH) && c1 && !c2) {
                        ogs_error("No MB-SMF found; reporting the MBS Session update as failed");
                        _mbs_session_do_update_error_callback(sess, NULL);
                    } else {
                        ogs_error("No MB-SMF found for a %s request; it was not sent", method ? method : "(unknown)");
                    }
                }
                break;
            CASE(OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION)
                /* process response to MBS Session request */
                SWITCH(xact->request->h.resource.component[0])
                CASE(OGS_SBI_RESOURCE_NAME_MBS_SESSIONS)
                    SWITCH(xact->request->h.resource.component[1])
                    CASE("OGS_SWITCH_NULL")
                        /* .../mbs-sessions */
                        SWITCH(xact->request->h.method)
                        CASE(OGS_SBI_HTTP_METHOD_POST)
                            /* Create MBS Session */
                            __upgrade_to_full_response_parse(&message, response);
                            if (response->status >= 200 && response->status < 300) {
                                ogs_debug("Client response for Create MBS Session received");
                                if (_nmbsmf_mbs_session_parse(&message, sess) == OGS_OK) {
                                    _mbs_session_do_created_callback(sess);
                                    /* push pending changes (further subscriptions, etc) */
                                    _mbs_session_push_changes(sess);
                                } else {
                                    ogs_warn("Errors in response from MB-SMF");
                                    _mbs_session_do_create_error_callback(sess, NULL);
                                }
                            } else {
                                ogs_error("MB-SMF responded with a %i status code", response->status);
                                _mbs_session_do_create_error_callback(sess, message.ProblemDetails);
                            }
                            break;
                        DEFAULT
                            break;
                        END
                        break;
                    CASE(OGS_SBI_RESOURCE_NAME_SUBSCRIPTIONS)
                        SWITCH(xact->request->h.resource.component[2])
                        CASE("OGS_SWITCH_NULL")
                            /* .../mbs-sessions/subscriptions */
                            SWITCH(xact->request->h.method)
                            CASE(OGS_SBI_HTTP_METHOD_POST)
                                _nmbsmf_mbs_session_subscription_response(sess, &message, response);
                                break;
                            DEFAULT
                                break;
                            END
                            break;
                        DEFAULT
                            /* .../mbs-sessions/subscriptions/{subscription-id} */
                            SWITCH(xact->request->h.method)
                            CASE(OGS_SBI_HTTP_METHOD_PATCH)
                                _nmbsmf_mbs_session_subscription_patch_response(sess, xact->request->h.resource.component[2], response);
                                break;
                            DEFAULT
                                break;
                            END
                            break;
                        END
                        break;
                    DEFAULT
                        /* .../mbs-sessions/{mbs-session-id}/... */
                        const char *mbs_session_id = xact->request->h.resource.component[1];

                        SWITCH(xact->request->h.resource.component[2])
                        CASE("OGS_SWITCH_NULL")
                            /* .../mbs-sessions/{mbs-session-id} */
                            SWITCH(xact->request->h.method)
                            CASE(OGS_SBI_HTTP_METHOD_DELETE)
                                sbi_object = _ref_count_sbi_object_ref(sess->sbi_object);
                                _nmbsmf_mbs_session_delete_response(sess, &message, response);
                                break;
                            CASE(OGS_SBI_HTTP_METHOD_PATCH)
                                /* Only the header was parsed above, which leaves res_status at 0 and the
                                   body unread, so every answer, a refusal included, looked like "no
                                   change". Parsed in full, as the create's response is. */
                                __upgrade_to_full_response_parse(&message, response);
                                _nmbsmf_mbs_session_patch_response(sess, &message, response);
                                break;
                            DEFAULT
                                break;
                            END
                            break;
                        DEFAULT
                            /* .../mbs-sessions/{mbs-session-id}/... */
                            ogs_warn("Response for unknown path: .../mbs-sessions/%s/%s...", mbs_session_id, xact->request->h.resource.component[2]);
                            break;
                        END
                        break;
                    END
                    break;
                DEFAULT
                    /* .../... */
                    break;
                END
                break;
            DEFAULT
                /* unknown service */
                break;
            END
            ogs_sbi_message_free(&message);
            break;
        default: /* xact->service_name */
            break;
        }

        if (response) ogs_sbi_response_free(response);

        break;
    }
    case OGS_EVENT_SBI_TIMER:
    {
        ogs_debug("Timer id = %i (%s)", e->timer_id, ogs_timer_get_name(e->timer_id));

        switch (e->timer_id) {
        case OGS_TIMER_SBI_CLIENT_WAIT:
        {
            /* client call timed out */
            ogs_pool_id_t xact_id = OGS_POINTER_TO_UINT(e->sbi.data);
            if (xact_id < OGS_MIN_POOL_ID || xact_id > OGS_MAX_POOL_ID) return false;

            xact = ogs_sbi_xact_find_by_id(xact_id);
            if (!xact) return false;

            _priv_mbs_context_t *mbs_context = _mbs_context_from_sbi_object(xact->sbi_object);
            if (mbs_context) {
                /* A request of an MBS session context that nobody answered. The callback may free the context. */
                sbi_object = _ref_count_sbi_object_ref(mbs_context->sbi_object);
                _nmbsmf_mbs_context_request_timed_out(mbs_context, xact->request);
                break;
            }

            _priv_mbs_session_t *sess = _context_sbi_object_to_session(xact->sbi_object);
            _priv_tmgi_t *tmgi = _context_sbi_object_to_tmgi(xact->sbi_object);
            /* A TMGI request has no session: a request for a TMGI that nobody answered is ours as well */
            if (!sess && !tmgi) return false;

            ogs_debug("Client response timeout for MBS Session [%p (%p)]", sess, _priv_mbs_session_to_public(sess));

            switch (xact->service_name) {
            case OpenAPI_service_name_nmbsmf_tmgi:
            {
                SWITCH(xact->request->h.resource.component[0])
                CASE(OGS_SBI_RESOURCE_NAME_TMGI)
                    SWITCH(xact->request->h.resource.component[1])
                    CASE("OGS_SWITCH_NULL")
                        /* .../tmgi */
                        SWITCH(xact->request->h.method)
                        CASE(OGS_SBI_HTTP_METHOD_POST)
                            /* Allocate/Refresh TMGIs */
                            ogs_warn("Allocate TMGI request timed out");
                            if (tmgi && tmgi->callback) {
                                tmgi->callback(_priv_tmgi_to_public(tmgi), OGS_ETIMEDOUT, NULL, tmgi->callback_data);
                            }
                            break;
                        CASE(OGS_SBI_HTTP_METHOD_DELETE)
                            /* Deallocate TMGIs */
                            ogs_warn("Deallocate TMGI request timed out");
                            if (tmgi && tmgi->callback) {
                                tmgi->callback(_priv_tmgi_to_public(tmgi), OGS_ETIMEDOUT, NULL, tmgi->callback_data);
                            }
                            if (tmgi && tmgi->release_after_deallocate) unanswered_tmgi = tmgi;
                            break;
                        DEFAULT
                            break;
                        END
                        break;
                    DEFAULT
                        break;
                    END
                    break;
                DEFAULT
                    break;
                END
                break;
            }
            case OpenAPI_service_name_nmbsmf_mbssession:
            {
                SWITCH(xact->request->h.resource.component[0])
                CASE(OGS_SBI_RESOURCE_NAME_MBS_SESSIONS)
                    SWITCH(xact->request->h.resource.component[1])
                    CASE("OGS_SWITCH_NULL")
                        /* .../mbs-sessions */
                        SWITCH(xact->request->h.method)
                        CASE(OGS_SBI_HTTP_METHOD_POST)
                            /* Create MBS Session */
                            ogs_warn("Create MBS Session request timed out");
                            _mbs_session_do_create_timeout_callback(sess);
                            break;
                        DEFAULT
                            break;
                        END
                        break;
                    DEFAULT
                        break;
                    END
                    break;
                DEFAULT
                    break;
                END
                break;
            }
            default:
                break;
            }
            break;
        }
        default:
            return false;
        }
        break;
    }
    default:
        return false;
    }

    if (xact) ogs_sbi_xact_remove(xact);
    if (sbi_object) _ref_count_sbi_object_unref(sbi_object);
    if (unanswered_tmgi) _tmgi_free(unanswered_tmgi); /* after the transaction: it names the object that this releases */

    return true;
}

MB_SMF_CLIENT_API const char *mb_smf_sc_event_get_name(ogs_event_t *e)
{
    if (ogs_likely(e)) {
        if (e->id < OGS_MAX_NUM_OF_PROTO_EVENT)
            return ogs_event_get_name(e);
        /* If we have local event types, get name here */
    }
    return NULL;
}

/* Private functions */

static int __upgrade_to_full_response_parse(ogs_sbi_message_t *message, ogs_sbi_response_t *response)
{
    char *method = response->h.method;
    ogs_sbi_message_free(message);
    response->h.method = NULL;
    ogs_sbi_header_free(&response->h);
    response->h.method = method;
    return ogs_sbi_parse_response(message, response);
}

/* The answer to a request of an MBS session context, or the answer of the NRF to the discovery of the MB-SMF for it.
 * Returns true if the transaction goes on (the discovery found the MB-SMF and the request is sent again with it). */
static bool __process_mbs_context_response(ogs_sbi_xact_t *xact, ogs_sbi_response_t *response, _priv_mbs_context_t *context)
{
    ogs_sbi_message_t message = {};
    bool xact_goes_on = false;

    if (!response || ogs_sbi_parse_header(&message, &response->h) != OGS_OK) {
        ogs_error("Failed to parse header from client response for MB-SMF MBS session context transaction");
        _nmbsmf_mbs_context_request_failed(context, xact->request);
        ogs_sbi_message_free(&message);
        return false;
    }

    SWITCH(message.h.service.name)
    CASE(OpenAPI_service_name_ToString(OpenAPI_service_name_nnrf_disc))
        if (_nnrf_disc_handle(xact, &message, response) == OGS_OK) {
            xact_goes_on = true;
        } else {
            ogs_error("No MB-SMF found for a request of an MBS session context; it was not sent");
            _nmbsmf_mbs_context_request_failed(context, xact->request);
        }
        break;
    CASE(OGS_SBI_SERVICE_NAME_NMBSMF_MBS_SESSION)
        _nmbsmf_mbs_context_answer(context, xact->request, response);
        break;
    DEFAULT
        break;
    END

    ogs_sbi_message_free(&message);
    return xact_goes_on;
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
