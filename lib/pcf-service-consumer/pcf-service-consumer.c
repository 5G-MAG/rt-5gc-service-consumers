/*
License: 5G-MAG Public License (v1.0)
Copyright: (C) 2022 British Broadcasting Corporation

For full license terms please see the LICENSE file distributed with this
program. If this file is missing then the license can be retrieved from
https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
*/

#include "pcf-build.h"
#include "pcf-service-consumer.h"
#include "pcf-client-sess.h"
#include "npcf-process.h"
#include "pcf-bdt.h"
#include "utils.h"
#include "pcf-evsubsc.h"
#include "pcf-qosmon.h"


pcf_session_t *pcf_session_new(const ogs_sockaddr_t *pcf_address)
{
    pcf_session_t *pcf_session;
    OpenAPI_uri_scheme_e scheme = OpenAPI_uri_scheme_http;

    pcf_session = ogs_calloc(1, sizeof(pcf_session_t));
    if(!pcf_session){
        return NULL;
    }
    ogs_copyaddrinfo(&pcf_session->pcf_addr, pcf_address);
    pcf_session->client = ogs_sbi_client_add(scheme, NULL, 0,
            pcf_session->pcf_addr->ogs_sa_family == AF_INET6 ?
                NULL : pcf_session->pcf_addr,
            pcf_session->pcf_addr->ogs_sa_family == AF_INET6 ?
                pcf_session->pcf_addr : NULL);
    if(!pcf_session->client) {
	ogs_freeaddrinfo(pcf_session->pcf_addr);
	ogs_free(pcf_session);
        return NULL;
    }
    ogs_list_init(&pcf_session->pcf_app_sessions);
    ogs_list_add(&pcf_self()->pcf_sessions, pcf_session);
    return pcf_session;
}

void pcf_service_consumer_final(void)
{
    _pcf_bdt_policies_free_all();
    pcf_context_final();
}

void pcf_session_free(pcf_session_t *session)
{
    if (!session) return;
    pcf_sess_remove_all(session);  //Free pcf_app_sessions
    _pcf_bdt_policies_remove_all(session);
    ogs_list_remove(&pcf_self()->pcf_sessions, session);
    if(session->pcf_addr)
    	ogs_freeaddrinfo(session->pcf_addr);
    if(session->client)
        ogs_sbi_client_remove(session->client);
    ogs_free(session);
}

static bool create_app_session(pcf_session_t *session,
                const ue_network_identifier_t *ue_connection, const pcf_app_session_options_t *options,
                OpenAPI_list_t *media_component,
                pcf_app_session_notification_callback notify_callback, void *notify_user_data,
                pcf_app_session_change_callback change_callback, void *change_user_data,
                pcf_app_session_result_callback result_callback, void *result_user_data)
{
    pcf_app_session_t *sess; 
    ogs_sbi_request_t *request;
    bool rv;
    char what[96];

    /*
     * TS 29.500 V19.7.1 clause 6.6.2: what relates to a feature is sent only if the feature is supported (clause 5.8 of TS 29.514: here what the library
     * offers, the PCF has not answered yet). An event or an attribute of another feature is not sent: the creation is refused, as the application
     * would otherwise wait for notifications that no callback can get (CONSUMERS audit O11, O13).
     */
    if (!pcf_events_subscription_allowed(options->events, options->events_subscription, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what))) {
        ogs_error("The application session context is not created: %s is not offered by this library", what);
        return false;
    }

    /* the same for the QoS monitoring request: what it makes is checked as what the application gives, and a request that is not valid is refused */
    if (options->qos_monitoring) {
        OpenAPI_events_subsc_req_data_t qm;
        bool allowed;

        memset(&qm, 0, sizeof(qm));
        qm.events = OpenAPI_list_create();
        ogs_assert(qm.events);
        if (pcf_qos_monitoring_given(options->events_subscription)) {
            ogs_error("The application session context is not created: the QoS monitoring of the request and of the events subscription cannot both be given");
            pcf_qos_monitoring_release(&qm);
            return false;
        }
        if (!pcf_qos_monitoring_build(options->qos_monitoring, &qm, what, sizeof(what))) {
            ogs_error("The application session context is not created: the QoS monitoring request is not valid: %s", what);
            pcf_qos_monitoring_release(&qm);
            return false;
        }
        allowed = pcf_events_subscription_allowed(PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING, &qm, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what));
        pcf_qos_monitoring_release(&qm);
        if (!allowed) {
            ogs_error("The application session context is not created: %s is not offered by this library", what);
            return false;
        }
    }

    /* and the evSubsc of the media subcomponents (clause 4.2.2.23.2) */
    if (!pcf_qos_monitoring_media_components_allowed(media_component, false, PCF_LIB_FEATURES, PCF_LIB_FEATURES_HI, what, sizeof(what))) {
        ogs_error("The application session context is not created: %s is not offered by this library", what);
        return false;
    }

    /* the notifications of the events of the subscription details go to the same callback */
    sess = _pcf_app_session_new(session, ue_connection,
                                options->events | events_subsc_req_data_to_events_mask(options->events_subscription) |
                                (options->qos_monitoring ? PCF_APP_SESSION_EVENT_TYPE_QOS_MONITORING : 0),
                                notify_callback, notify_user_data, change_callback, change_user_data);
    if(!sess)
        return false;
    sess->qos_monitoring.callback = options->qos_monitoring_callback;
    sess->qos_monitoring.user_data = options->qos_monitoring_user_data;
    sess->result.callback = result_callback;
    sess->result.user_data = result_user_data;
    sess->operation = PCF_APP_SESSION_OP_CREATE;

    request = pcf_policyauthorization_request_create(sess, media_component, options);
    if (!request) {
        /* nothing was sent, so nobody is waiting for an answer: the object goes without calling the callback */
        ogs_error("The request to create the application session context cannot be built");
        _pcf_app_session_free(sess);
        return false;
    }
    rv =  ogs_sbi_client_send_request(session->client, client_notify_cb, request, sess);
    if (ogs_unlikely(rv == false)) {
        ogs_error("Error sending request");
        _pcf_app_session_free(sess);
    }
    ogs_sbi_request_free(request);
    return rv;
}

bool pcf_session_create_app_session(pcf_session_t *session,
                const ue_network_identifier_t *ue_connection, int events,
                OpenAPI_list_t *media_component,
                pcf_app_session_notification_callback notify_callback, void *notify_user_data,
                pcf_app_session_change_callback change_callback, void *change_user_data)
{
    pcf_app_session_options_t options;

    memset(&options, 0, sizeof(options));
    options.events = events;
    return create_app_session(session, ue_connection, &options, media_component, notify_callback, notify_user_data,
                              change_callback, change_user_data, NULL, NULL);
}

bool pcf_session_create_app_session_with_result(pcf_session_t *session,
                const ue_network_identifier_t *ue_connection, int events,
                OpenAPI_list_t *media_component,
                pcf_app_session_notification_callback notify_callback, void *notify_user_data,
                pcf_app_session_result_callback result_callback, void *result_user_data)
{
    pcf_app_session_options_t options;

    if (!result_callback) return false;
    memset(&options, 0, sizeof(options));
    options.events = events;
    return create_app_session(session, ue_connection, &options, media_component, notify_callback, notify_user_data,
                              NULL, NULL, result_callback, result_user_data);
}

bool pcf_session_create_app_session_with_options(pcf_session_t *session,
                const ue_network_identifier_t *ue_connection, const pcf_app_session_options_t *options,
                OpenAPI_list_t *media_component,
                pcf_app_session_notification_callback notify_callback, void *notify_user_data,
                pcf_app_session_result_callback result_callback, void *result_user_data)
{
    if (!result_callback || !options) return false;
    return create_app_session(session, ue_connection, options, media_component, notify_callback, notify_user_data,
                              NULL, NULL, result_callback, result_user_data);
}

bool pcf_session_update_app_session(pcf_app_session_t *app_sess, OpenAPI_list_t *media_component)
{
    /*
     * Implementation choice, text silent, see CONSUMERS audit O9 (no CR): the update is sent whether or not PatchCorrection (feature 28) was
     * negotiated. TS 29.514 V19.8.0 clauses 4.2.3.2 and 5.8 give no other way to update a context, only the remark that without the feature the
     * interoperability "can only be ensured when it is not required the update"; the PCF answers (or refuses) it, and the application is told.
     */

    ogs_sbi_request_t *request;
    bool rv;
    pcf_app_session_t *sess;
    char what[96];

    if(!app_sess)
        return false;

    sess = _pcf_client_context_active_sessions_exists(app_sess);

    if(sess){

        /* the evSubsc of the media subcomponents need what the PCF negotiated (clause 4.2.3.23.2) */
        if (!pcf_qos_monitoring_media_components_allowed(media_component, true, sess->policyauthorization_features,
                    sess->policyauthorization_features_hi, what, sizeof(what))) {
            ogs_error("The application session context is not updated: %s was not negotiated with the PCF", what);
            return false;
        }
        request = pcf_policyauthorization_request_update(sess, media_component);
        if (!request) {
            ogs_error("The request to update the application session context cannot be built");
            return false;
        }
        sess->operation = PCF_APP_SESSION_OP_UPDATE;

        rv =  ogs_sbi_client_send_request(sess->pcf_session->client, client_notify_cb, request, sess);
        ogs_expect(rv == true);
        if (rv == false){
            ogs_error("Error sending request");
            ogs_sbi_request_free(request);
            return false;
        }

        ogs_sbi_request_free(request);
        return true;
    }
    return false;
}


uint64_t pcf_app_session_get_features(const pcf_app_session_t *sess)
{
    return (sess && sess->pcf_app_session_id) ? sess->policyauthorization_features : 0;
}

uint64_t pcf_app_session_get_features_hi(const pcf_app_session_t *sess)
{
    return (sess && sess->pcf_app_session_id) ? sess->policyauthorization_features_hi : 0;
}

void pcf_app_session_free(pcf_app_session_t *sess)
{   
    ogs_sbi_request_t *request;
    bool rv;

    if(!sess) return;

    if (!sess->pcf_session || !sess->pcf_session->client || !sess->pcf_app_session_id) {
        /* the PCF has not (yet) created the context, so there is nothing to delete there */
        ogs_error("The AF application session context cannot be deleted: it has not been created in the PCF");
        return;
    }

    request = pcf_policyauthorization_request_delete(sess);
    if (!request) {
        ogs_error("The request to delete the application session context cannot be built");
        return;
    }
    sess->operation = PCF_APP_SESSION_OP_DELETE;
    rv =  ogs_sbi_client_send_request(sess->pcf_session->client, client_notify_cb, request, sess);
    if (rv == false){
        ogs_error("Error sending request to delete");
       
    }
    ogs_sbi_request_free(request);

    /*_pcf_app_session_free(sess);*/
}

bool pcf_app_session_subscribe_event(pcf_app_session_t *app_session,
                OpenAPI_events_subsc_req_data_t *evt_subsc_req, pcf_app_session_notification_callback callback,
                void *user_data)
{
    ogs_sbi_request_t *request;
    bool rv;
    int merged = 0;
    int events_mask;
    bool added;
    pcf_event_notification_t *node;
    OpenAPI_events_subsc_req_data_t *before;

    char what[96];

    if(!app_session || !callback)
        return false;

    /* only what the PCF and the library both support is sent (TS 29.500 V19.7.1 clause 6.6.2); see pcf_session_create_app_session() */
    if (!pcf_events_subscription_allowed(0, evt_subsc_req, app_session->policyauthorization_features, app_session->policyauthorization_features_hi,
                what, sizeof(what))) {
        ogs_error("The events are not subscribed: %s is not supported for this application session context", what);
        return false;
    }

    events_mask = events_subsc_req_data_to_events_mask(evt_subsc_req);
    /* the PUT request carries all the events (TS 29.514 clause 4.2.6.2): what is held now comes back if the PCF does not accept them */
    before = _pcf_app_session_events_copy(app_session);
    added = _pcf_app_session_add_event_notification(app_session, events_mask, callback, user_data);
    node = added ? ogs_list_last(&app_session->pcf_event_notifications) : NULL;

    merged = merge_event_subsc_to_app_session_context(app_session, evt_subsc_req);

    if (merged) {
        _pcf_app_session_events_hold(app_session, before);
        if (node) node->pending = true;

        request = pcf_policyauthorization_req_subscribe_event(app_session);
        if (!request) {
            ogs_error("The request to subscribe to events cannot be built");
            _pcf_app_session_events_refused(app_session);
            return false;
        }

        app_session->operation = PCF_APP_SESSION_OP_EVENTS;
        rv =  ogs_sbi_client_send_request(app_session->pcf_session->client, client_notify_cb, request, app_session);

        ogs_sbi_request_free(request);
        if (rv == false){
            ogs_error("Error sending the request to subscribe to events");
            _pcf_app_session_events_refused(app_session);
            return false;
        }
    } else if (before) {
        OpenAPI_events_subsc_req_data_free(before);
    }

    return true;
}

bool pcf_app_session_unsubscribe_event(pcf_app_session_t *app_session,
                OpenAPI_events_subsc_req_data_t *evt_subsc_req)
{
    ogs_sbi_request_t *request;
    bool rv;

    if(!app_session)
        return 0;

    request = pcf_policyauthorization_req_unsubscribe_event(app_session);
    if (!request) {
        ogs_error("The request to unsubscribe from events cannot be built");
        return false;
    }

    app_session->operation = PCF_APP_SESSION_OP_EVENTS;
    rv =  ogs_sbi_client_send_request(app_session->pcf_session->client, client_notify_cb, request, app_session);

    if (rv == false){
       ogs_error("Error sending request to delete");
    }
    ogs_sbi_request_free(request);

    return 1;

}

bool pcf_session_process_event(ogs_event_t *e)
{
    return _pcf_process_event(e);
}

/******************* Private functions ********************/

int client_notify_cb(int status, ogs_sbi_response_t *response, void *data)
{
    int rv;
    ogs_event_t *event;

    ogs_assert(data);

    if (status != OGS_OK) {
        ogs_log_message(
                status == OGS_DONE ? OGS_LOG_DEBUG : OGS_LOG_WARN, 0,
                "client_notify_cb() failed [%d]", status);
    }

    event = ogs_event_new(OGS_EVENT_SBI_CLIENT);
    event->sbi.response = response;
    event->sbi.data = data;
    event->sbi.state = status;

    rv = ogs_queue_push(ogs_app()->queue, event);
    if (rv !=OGS_OK) {
        ogs_error("OGS Queue Push failed %d", rv);
        /* at shutdown the queue refuses the event, and a request that was cut off has no response */
        if (response) ogs_sbi_response_free(response);
        ogs_event_free(event);
        return OGS_ERROR;
    }

    ogs_pollset_notify(ogs_app()->pollset);
	    
    return (status == OGS_OK)?OGS_OK:OGS_ERROR;
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

void pcf_media_components_free(OpenAPI_list_t *media_components)
{
    _pcf_media_components_free(media_components, false);
}

void pcf_media_components_rm_free(OpenAPI_list_t *media_components_rm)
{
    _pcf_media_components_free(media_components_rm, true);
}
