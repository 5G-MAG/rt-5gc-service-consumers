/*
License: 5G-MAG Public License (v1.0)
Copyright: (C) 2023 British Broadcasting Corporation

For full license terms please see the LICENSE file distributed with this
program. If this file is missing then the license can be retrieved from
https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
*/

#include "ogs-proto.h"
#include "ogs-sbi.h"

#include "pcf-client-sess.h"
#include "pcf-client.h"
#include "context.h"
#include "pcf-bdt.h"
#include "utils.h"

#include "npcf-process.h"
#include "pcf-handler.h"


#ifdef __cplusplus
extern "C" {
#endif

static const char *_event_get_name(ogs_event_t *e);

/*
 * The request of the operation that waits ended with no answer that can be used: the connection failed, or the answer cannot be read. The PCF is taken
 * to have done nothing: the status and the details of an earlier answer are not the result of this one, the change of the events subscription is given
 * back, and the requester is told. The object stays after an update or a change of the events subscription; a create that failed and a delete are
 * released.
 */
static void operation_without_answer(pcf_app_session_t *sess)
{
    _pcf_app_session_set_answer(sess, 0, NULL);
    if (sess->operation == PCF_APP_SESSION_OP_EVENTS) _pcf_app_session_events_refused(sess);
    if (sess->operation == PCF_APP_SESSION_OP_UPDATE || sess->operation == PCF_APP_SESSION_OP_EVENTS)
        _pcf_app_session_change_callback_call(sess, true);
    else
        pcf_app_sess_remove(sess);
}

bool _pcf_process_event(ogs_event_t *e)
{

    /* check if we're ready */
    if (pcf_self() == NULL) return false;

    ogs_debug("_pcf_process_event: %s", _event_get_name(e));

    switch (e->id) {
        case OGS_EVENT_SBI_SERVER:
            {
                int rv;
                ogs_sbi_request_t *request = e->sbi.request;
                ogs_sbi_message_t message;
                ogs_sbi_stream_t *stream = NULL;
                ogs_sbi_server_t *server;
                pcf_session_t *pcf_session;

                ogs_assert(request);

                /* the event carries the id of the stream, which may be gone */
                stream = ogs_sbi_stream_find_by_id(
                        OGS_POINTER_TO_UINT(e->sbi.data));
                if (!stream) {
                    /* not resolvable, so not one of our notifications */
                    return false;
                }

                server = ogs_sbi_server_from_stream(stream);
                ogs_assert(server);

                /* the BDT warning notification of the PCF goes to the notification URI of a BDT policy, on any server of the application */
                if (_pcf_bdt_process_server_event(e, stream))
                    return true;

                /* Check this event is from one of our notification servers */
                rv = 0;
                ogs_list_for_each(&pcf_self()->pcf_sessions, pcf_session) {
                    if (_pcf_session_has_notification_server(pcf_session, server)) {
                        rv = 1;
                        break;
                    }
                }
                if (!rv) {
                    /* This didn't come in on one of our notification servers so ignore it */
                    return false;
                }

                rv = ogs_sbi_parse_header(&message, &request->h);
                if (rv != OGS_OK) {
                    /* the request came in on a notification server of the library: the PCF that sent it is answered */
                    static const char *err = "The path of the request has no service name and API version";
                    ogs_error("Failed to parse request headers");
                    ogs_sbi_message_free(&message);
                    ogs_assert(true == ogs_sbi_server_send_error(stream, OGS_SBI_HTTP_STATUS_BAD_REQUEST, NULL, "Bad request", err, NULL));
                    return true;
                }

                ogs_debug("OGS_EVENT_SBI_SERVER: service=%s, component[0]=%s", message.h.service.name, message.h.resource.component[0]);
                if (message.h.service.name) {
                    SWITCH(message.h.service.name)
                    CASE(OpenAPI_service_name_ToString(OpenAPI_service_name_npcf_policyauthorization))
                        if (message.h.resource.component[0]) {
                            SWITCH(message.h.resource.component[0])
                            CASE("app-session-instance")
                                if (message.h.resource.component[1]) {
                                    char *endptr = NULL;
                                    uint64_t instance_id;

                                    instance_id = (uint64_t)strtoull(message.h.resource.component[1], &endptr, 10);
                                    if (endptr && *endptr == '\0') {
                                        /* the URL names the object by an identifier of its own, which is looked up in the registered ones */
                                        pcf_app_session_t *app_session = _pcf_app_session_find_by_instance_id(instance_id);
                                        if (app_session) {
                                            if (message.h.resource.component[2] &&
                                                !strcmp(message.h.resource.component[2], "notify")) {
                                                /* process notifications */
                                                OpenAPI_events_notification_t *notifications;
                                                cJSON *json;

                                                json = cJSON_Parse(request->http.content);
                                                if (!json) {
                                                    /* send error response */
                                                    static const char *error = "Bad JSON in request body";
                                                    ogs_error("%s", error);
                                                    ogs_assert(true == ogs_sbi_server_send_error(stream,
                                                                OGS_SBI_HTTP_STATUS_BAD_REQUEST,
                                                                &message, "Bad content", error, NULL));
                                                    break;
                                                }
                                                notifications = OpenAPI_events_notification_parseFromJSON(json);
                                                if (!notifications) {
                                                    /* send error response */
                                                    static const char *error = "Unable to parse EventsNotification body";
                                                    ogs_error("%s", error);
                                                    ogs_assert(true == ogs_sbi_server_send_error(stream,
                                                                OGS_SBI_HTTP_STATUS_BAD_REQUEST,
                                                                &message, "Bad content", error, NULL));
                                                } else {
                                                    ogs_sbi_response_t *response;

                                                    ogs_debug("Sending PCF notification to callback");

                                                    /* do notification callbacks */
                                                    _pcf_app_session_notifications_callback_call(app_session, notifications);
                                                    /* the callbacks have had the notifications for the duration of the call */
                                                    OpenAPI_events_notification_free(notifications);

                                                    /* send OK response */
                                                    response = ogs_sbi_build_response(&message, OGS_SBI_HTTP_STATUS_NO_CONTENT);
                                                    ogs_assert(response);
                                                    ogs_assert(true == ogs_sbi_server_send_response(stream, response));
                                                }
                                                cJSON_Delete(json);
                                            } else if (message.h.resource.component[2] &&
                                                       !strcmp(message.h.resource.component[2], "terminate")) {
                                                /* the PCF ended the AppSessionContext (TS 29.514 Npcf_PolicyAuthorization_Notify, termination request) */
                                                ogs_sbi_response_t *response;

                                                ogs_info("The PCF terminated an application session context");
                                                app_session->operation = PCF_APP_SESSION_OP_TERMINATED;
                                                _pcf_app_session_set_answer(app_session, 0, NULL);
                                                /*
                                                 * The TerminationInfo (table 5.5.3.3.1-2) says why: its termCause goes to the application. A body that
                                                 * cannot be read does not stop the termination: the PCF said that the context is no longer valid. The
                                                 * request is the SBI server's and is released when the response has been sent: it is read before.
                                                 */
                                                _pcf_app_session_set_termination_cause(app_session, request->http.content);
                                                response = ogs_sbi_build_response(&message, OGS_SBI_HTTP_STATUS_NO_CONTENT);
                                                ogs_assert(response);
                                                ogs_assert(true == ogs_sbi_server_send_response(stream, response));
                                                if (!_pcf_app_session_change_callback_call(app_session, true))
                                                    ogs_error("AppSession Change callback failed");
                                                /*
                                                 * The notification triggers the NF service consumer to request the termination of the
                                                 * application session context (clause 4.2.5.3): the application has been told, so the
                                                 * library deletes the context in the PCF by itself and releases the object when the
                                                 * PCF has answered.
                                                 */
                                                app_session->result.callback = NULL;
                                                app_session->change.callback = NULL;
                                                pcf_app_session_free(app_session);
                                            } else {
                                                char *err = ogs_msprintf("Unknown notification operation \"%s\"",
                                                                         message.h.resource.component[2]);
                                                ogs_error("%s", err);
                                                ogs_assert(true == ogs_sbi_server_send_error(stream,
                                                           OGS_SBI_HTTP_STATUS_BAD_REQUEST,
                                                           &message, "Bad content", err, NULL));
                                                ogs_free(err);
                                            }
                                        } else {
                                            char *err = ogs_msprintf("Session instance %s does not exist", message.h.resource.component[1]);
                                            ogs_warn("%s", err);
                                            ogs_assert(true == ogs_sbi_server_send_error(stream, OGS_SBI_HTTP_STATUS_NOT_FOUND,
                                                       &message, "Not found", err, NULL));
                                            ogs_free(err);
                                        }
                                    } else {
                                        char *err = ogs_msprintf("Bad session instance id \"%s\"", message.h.resource.component[1]);
                                        ogs_error("%s", err);
                                        ogs_assert(true == ogs_sbi_server_send_error(stream, OGS_SBI_HTTP_STATUS_BAD_REQUEST,
                                                   &message, "Bad request", err, NULL));
                                        ogs_free(err);
                                    }
                                } else {
                                    static const char *err = "App session id missing from PCF notification";
                                    ogs_error("%s", err);
                                    ogs_assert(true == ogs_sbi_server_send_error(stream,
                                               OGS_SBI_HTTP_STATUS_BAD_REQUEST,
                                               &message, "Missing path value", err, NULL));
                                }
                                break;
                            DEFAULT
                                char *err = ogs_msprintf("Unknown object type \"%s\" in PCF notification",
                                                         message.h.resource.component[0]);
                                ogs_error("%s", err);
                                ogs_assert(true == ogs_sbi_server_send_error(stream,
                                           OGS_SBI_HTTP_STATUS_BAD_REQUEST,
                                           &message, "Bad request", err, NULL));
                                ogs_free(err);
                            END
                        } else {
                            static const char *err = "Object type missing from PCF notification";
                            ogs_error("%s", err);
                            ogs_assert(true == ogs_sbi_server_send_error(stream,
                                       OGS_SBI_HTTP_STATUS_BAD_REQUEST,
                                       &message, "Missing path value", err, NULL));
                        }
                        break;
                    DEFAULT
                        char *err = ogs_msprintf("Unknown service name \"%s\" in PCF notification", message.h.service.name);
                        ogs_error("%s", err);
                        ogs_assert(true == ogs_sbi_server_send_error(stream, OGS_SBI_HTTP_STATUS_BAD_REQUEST,
                                   &message, "Bad request", err, NULL));
                        ogs_free(err);
                    END
                } else {
                    static const char *err = "Missing service name from URL path";
                    ogs_error("%s", err);
                    ogs_assert(true == ogs_sbi_server_send_error(stream,
                               OGS_SBI_HTTP_STATUS_BAD_REQUEST,
                               &message, "Missing service name", err, NULL));
                }
                ogs_sbi_message_free(&message);
                /* the request belongs to the SBI server, which releases it when the response has been sent */
                return true;
            }
            break;
        case OGS_EVENT_SBI_TIMER:
            /* the wait of a transaction that looks for a PCF through the NRF has run out */
            return _pcf_bdt_process_timer_event(e);

        case OGS_EVENT_SBI_CLIENT:
        {
            int rv;
            pcf_app_session_t *sess = NULL;

            /* the answer to a request about a BDT policy */
            if (_pcf_bdt_process_client_event(e))
                return true;

            sess = e->sbi.data;
            ogs_sbi_response_t *response = e->sbi.response;
            ogs_sbi_message_t message;

            if (!_pcf_app_session_exists(sess)) {
                /* not one of our client messages, ignore */
                return false;
            }

            switch (e->sbi.state) {
            case OGS_OK:
                /* normal operation - deal with the client response */
                ogs_assert(response);
                rv = ogs_sbi_parse_response(&message, response);
                if (rv != OGS_OK) {
                    ogs_error("Failed to parse response");
                    ogs_sbi_message_free(&message);
                    /* an answer that cannot be read is no answer: it ends as one that did not come */
                    operation_without_answer(sess);
                    break;
                }

                ogs_debug("OGS_EVENT_SBI_CLIENT: service=%s, component[0]=%s", message.h.service.name, message.h.resource.component[0]);

                /* what the PCF answered, for the result that the requester gets */
                _pcf_app_session_set_answer(sess, message.res_status, message.ProblemDetails);
                _pcf_app_session_set_answer_headers(sess, response);

                SWITCH(message.h.service.name)
                CASE(OpenAPI_service_name_ToString(OpenAPI_service_name_npcf_policyauthorization))
                    SWITCH(message.h.resource.component[0])
                    CASE(OGS_SBI_RESOURCE_NAME_APP_SESSIONS)
                        if (message.h.resource.component[1]) {
                            /* URL: .../app-session/<id>... */
                            sess = e->sbi.data;
                            ogs_assert(sess);
                            if (message.h.resource.component[2]) {
                                /* URL: .../app-session/<id>/<subresource> */
                                SWITCH(message.h.resource.component[2])
                                CASE("events-subscription")
	    		            pcf_policyauthorization_subscribe_event(sess, &message, response);
                                    break;
		                		    
                                CASE(OGS_SBI_RESOURCE_NAME_DELETE)
                                    /* TS 29.514 V19.8.0 clause 4.2.4.3 and table 5.3.3.4.2.2-2: the 200 carries the usage report (evsNotif) */
                                    if (message.res_status == OGS_SBI_HTTP_STATUS_OK)
                                        pcf_policyauthorization_delete_answer(sess, response);
			            pcf_policyauthorization_delete(sess);
                                    break;

                                DEFAULT
                                    ogs_error("Unknown AppSessionContext sub-resource [%s]", message.h.resource.component[2]);
                                END
                            } else {
                                /* URL: .../app-session/<id> */
                                SWITCH(message.h.method)
                                CASE(OGS_SBI_HTTP_METHOD_PATCH)
                                    if (message.res_status == OGS_SBI_HTTP_STATUS_OK) {
                                        pcf_policyauthorization_update(sess, &message);
                                    } else if (message.res_status == OGS_SBI_HTTP_STATUS_NO_CONTENT) {
                                        /* TS 29.514 V19.8.0 table 5.3.3.3.2-3: the context was modified and no representation of it is returned */
                                        if (!_pcf_app_session_change_callback_call(sess, false))
                                            ogs_error("AppSessionContext change callback failed");
				    } else {
                                        ogs_error("HTTP response error [%d]", message.res_status);
                                        /* the update was not accepted: the context in the PCF is unchanged and the requester is told */
                                        _pcf_app_session_change_callback_call(sess, true);
                                    }
                                    break;
                                DEFAULT
                                    ogs_error("Unknown HTTP method [%s]", message.h.method);
                                END
                            }
                        } else {
                            SWITCH(message.h.method)
                            CASE(OGS_SBI_HTTP_METHOD_POST)
                                ogs_debug("POST response: status = %i", message.res_status);
                                if (message.res_status == OGS_SBI_HTTP_STATUS_CREATED) {
                                    ogs_debug("message.res_status == OGS_SBI_HTTP_STATUS_CREATED");
                                    pcf_policyauthorization_create(sess, &message, response);
                                    ogs_debug("taking event for OGS_EVENT_SBI_CLIENT");
                                } else if (message.res_status == OGS_SBI_HTTP_STATUS_NOT_FOUND) {
                                    ogs_error("UE address not known by the PCF");
                                    if (sess) pcf_app_sess_remove(sess);
                                } else if (message.res_status == OGS_SBI_HTTP_STATUS_SEE_OTHER) {
                                    /*
                                     * Implementation choice, text silent about the consumer's action, see CONSUMERS audit O3 (no CR: library
                                     * behaviour): TS 29.514 V19.8.0 table 5.3.2.3.1-3 gives the Location of the existing context for 303 See Other
                                     * and nothing more. The create is reported as not done and the Location is in the result; the library
                                     * does not take over a context that it did not create.
                                     */
                                    ogs_warn("The PCF answered 303 See Other for the creation of an application session context: %s",
                                             sess && sess->redirect_location ? sess->redirect_location : "(no Location)");
                                    if (sess) pcf_app_sess_remove(sess);
                                } else {
                                    ogs_debug("Unknown response code %i when creating an AppSessionContext", message.res_status);
                                    if (sess) pcf_app_sess_remove(sess);
                                }
                                break;
                            DEFAULT
                                ogs_debug("Unknown method [%s] for .../" OGS_SBI_RESOURCE_NAME_APP_SESSIONS, message.h.method);
                            END
                        }
                        break;
                    DEFAULT
                        ogs_error("Unknown PCF Policy Authorization resource [%s]", message.h.resource.component[0]);
                        break;
                    END
                    break;

                DEFAULT
                    ogs_error("Unknown SBI service [%s]", message.h.service.name);
                    break;
                END

                ogs_sbi_message_free(&message);
                ogs_debug("end OGS_EVENT_SBI_CLIENT");
                break;
            case OGS_DONE:
                /* App shutting down - tidy up */
                ogs_debug("App shutting down client request aborted - destroying app session");
                if (sess) pcf_app_sess_remove(sess);
                break;
            case OGS_TIMEUP:
                /* The PCF did not answer in time: the application session is as it was, and the requester is told */
                ogs_warn("Timeout connecting to the PCF - app session unchanged");
                if (sess) {
                    _pcf_app_session_set_answer(sess, 0, NULL);
                    if (sess->operation == PCF_APP_SESSION_OP_EVENTS) _pcf_app_session_events_refused(sess);
                    if (sess->operation == PCF_APP_SESSION_OP_CREATE)
                        pcf_app_sess_remove(sess);
                    else if (sess->operation != PCF_APP_SESSION_OP_NONE)
                        _pcf_app_session_change_callback_call(sess, true);
                }
                break;
            default:
                /* Some other error happened - client request failed */
                ogs_debug("OGS_EVENT_SBI_CLIENT: SBI client response state = %i", e->sbi.state);
                if (response) {
                    ogs_error("Problem with %s %s request", response->h.method, response->h.uri);
                } else {
                    ogs_error("Problem with an HTTP request, no details given");
                }
                /* the request did not get to the PCF, or was cut off: the application session context in the PCF is as it was (as after a time out, above) */
                if (sess) operation_without_answer(sess);
                break;
            }

            if (response) ogs_sbi_response_free(response);
            return true;
        }     
        default:
            break;
    }

    return false;    
}

static const char *_event_get_name(ogs_event_t *e)
{
    if (e->id < OGS_MAX_NUM_OF_PROTO_EVENT)
        return ogs_event_get_name(e);
    return "Unknown Event Type";
}

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
