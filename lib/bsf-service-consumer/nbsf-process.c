/*
License: 5G-MAG Public License (v1.0)
Copyright: (C) 2023 British Broadcasting Corporation

For full license terms please see the LICENSE file distributed with this
program. If this file is missing then the license can be retrieved from
https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
*/

#include "ogs-proto.h"
#include "ogs-sbi.h"

#include "bsf-client-sess.h"
#include "context.h"
#include "local.h"
#include "log.h"
#include "utils.h"

#include "nbsf-process.h"

#ifdef __cplusplus
extern "C" {
#endif

bool _bsf_process_event(ogs_event_t *e)
{
    /* check if we're ready */
    if (_bsf_client_self() == NULL) return false;

    ogs_debug("_bsf_process_event: %s", _bsf_client_local_get_event_name(e));

    switch (e->id) {
        case OGS_EVENT_SBI_CLIENT:
        {
            int rv;
            ogs_sbi_response_t *response = e->sbi.response;
            ogs_sbi_message_t message;
            /* the event carries the id of the transaction, which may be gone */
            ogs_sbi_xact_t *xact = ogs_sbi_xact_find_by_id(OGS_POINTER_TO_UINT(e->sbi.data));
            bsf_client_sess_t *sess;
 
            if (!xact) return false;

            /* Check if this is one of ours */
            sess = ogs_container_of(xact->sbi_object, bsf_client_sess_t, sbi);
            if (!_bsf_client_context_active_sessions_exists(sess)) return false;

            ogs_assert(response);
            rv = ogs_sbi_parse_header(&message, &response->h);
            if (rv != OGS_OK) {
                ogs_error("Failed to parse response");
                ogs_sbi_message_free(&message);
                break;
            }
            message.res_status = response->status;

            ogs_debug("OGS_EVENT_SBI_CLIENT: service=%s, component[0]=%s", message.h.service.name, message.h.resource.component[0]);

            SWITCH(message.h.service.name)
            CASE(OpenAPI_service_name_ToString(OpenAPI_service_name_nnrf_disc))
                SWITCH(message.h.resource.component[0])
                CASE(OGS_SBI_RESOURCE_NAME_NF_INSTANCES)
                    {
                        ogs_debug("Got NF-Instances");
                        _bsf_client_context_log_debug();
                        ogs_debug("bsf_client_sess_t = %p", sess);

                        SWITCH(message.h.method)
                        CASE(OGS_SBI_HTTP_METHOD_GET)
                            if (message.res_status == OGS_SBI_HTTP_STATUS_OK) {
                                char *method = response->h.method; /* save this */
                                ogs_sbi_nf_instance_t *nf_instance;

                                ogs_sbi_message_free(&message);
                                response->h.method = NULL;
                                ogs_sbi_header_free(&response->h);
                                response->h.method = method;

                                rv = ogs_sbi_parse_response(&message, response);
                                if (rv != OGS_OK || !message.SearchResult) {
                                    /* the discovery of the NRF answers with a SearchResult: without one no BSF can be taken from the answer */
                                    ogs_error("Failed to parse response, or no SearchResult in it");
                                    /* the requester is told that there is no binding, and the request is released */
                                    _bsf_client_sess_retrieve_callback_call(sess, NULL);
                                    ogs_sbi_xact_remove(xact);
                                    _bsf_client_sess_free(sess);
                                    ogs_sbi_message_free(&message);
                                    ogs_sbi_response_free(response);
                                    return true;
                                }

                                /* a result that cannot be cached (validityPeriod 0, TS 29.510 table 6.2.6.2.2-1) still names the BSFs; the handler of Open5GS asserts on 0 */
                                if (message.SearchResult->validity_period == 0)
                                    message.SearchResult->validity_period = 1;
                                ogs_nnrf_disc_handle_nf_discover_search_result(message.SearchResult);
                                nf_instance = ogs_sbi_nf_instance_find_by_service(xact->service_name, xact->requester_nf_type);
                                if (!nf_instance) {
                                    /* the NRF knows no BSF: the request cannot be sent, so its requester is told */
                                    char *ip = ogs_ipstrdup(sess->ue_address);
                                    ogs_error("The NRF found no BSF to ask for the PCF binding of %s", ip);
                                    _bsf_client_sess_retrieve_callback_call(sess, NULL);
                                    ogs_free(ip);
                                    ogs_sbi_xact_remove(xact);
                                    _bsf_client_sess_free(sess);
                                } else if (!ogs_sbi_send_request_to_nf_instance(nf_instance, xact)) {
                                    /* the transaction is gone with the failure: the requester is told, and the request is released */
                                    ogs_error("The request for the PCF binding cannot be sent to the BSF that the NRF found");
                                    _bsf_client_sess_retrieve_callback_call(sess, NULL);
                                    _bsf_client_sess_free(sess);
                                }
                            }
                            break;

                        DEFAULT
                        END

                        ogs_sbi_response_free(response);
                        ogs_sbi_message_free(&message);
                        return true;
                    }
                DEFAULT
                END
                break;
            CASE(OpenAPI_service_name_ToString(OpenAPI_service_name_nbsf_management))
                SWITCH(message.h.resource.component[0])
                CASE(OGS_SBI_RESOURCE_NAME_PCF_BINDINGS)
                    {
                        ogs_debug("Got pcfBindings!");
                        _bsf_client_context_log_debug();
                        ogs_debug("bsf_client_sess_t = %p", sess);

                        if (message.res_status == OGS_SBI_HTTP_STATUS_OK) {
                            ogs_time_t expires;
                            char *method = response->h.method; /* save this */

                            ogs_sbi_message_free(&message);
                            response->h.method = NULL;
                            ogs_sbi_header_free(&response->h);
                            response->h.method = method;

                            rv = ogs_sbi_parse_response(&message, response);
                            if (rv != OGS_OK || !message.PcfBinding) {
                                /* a 200 carries the PcfBinding (TS 29.521 clause 4.2.4.2); one without it is no answer that can be used */
                                ogs_error("Failed to parse response, or no PcfBinding in it");
                                /* the requester is told that there is no binding, and the request is released */
                                _bsf_client_sess_retrieve_callback_call(sess, NULL);
                                ogs_sbi_xact_remove(xact);
                                _bsf_client_sess_free(sess);
                                ogs_sbi_message_free(&message);
                                ogs_sbi_response_free(response);
                                return true;
                            }

                            expires = _response_to_expiry_time(response);
                            /*
                             * Implementation choice, text silent, see CONSUMERS audit O16 (no CR): TS 29.500 V19.7.1 clause 5.2.2.2 gives the caching
                             * of a consumer by the headers only. The cache is keyed by the UE address, and an answer to a query with the narrowing
                             * keys (DNN, slice, SUPI, GPSI, IP domain; clause 4.2.4.2 of TS 29.521 for addresses that overlap) is the one of that
                             * combination: kept under the bare address it could answer a later query for the same address in another slice or
                             * domain. Such an answer is not kept.
                             */
                            if (!sess->narrowed)
                                _bsf_client_context_add_pcf_binding(sess->ue_address, message.PcfBinding, expires);
                            _bsf_client_sess_set_answer(sess, OGS_SBI_HTTP_STATUS_OK, response);

                            if (!_bsf_client_sess_retrieve_callback_call(sess, message.PcfBinding)) {
                                ogs_error("_bsf_client_sess_retrieve_callback_call() failed");
                            }
                        } else {
                            char *ip = ogs_ipstrdup(sess->ue_address);
                            ogs_error("Unable to find PCF binding for %s", ip);
                            /* the status and the cause of the answer go to the requester (204, 404, 400, and the 307 and 308 that are not followed) */
                            _bsf_client_sess_set_answer(sess, message.res_status, response);
                            _bsf_client_sess_retrieve_callback_call(sess, NULL);
                            ogs_free(ip);
                        }
                        ogs_sbi_xact_remove(xact);
                        ogs_sbi_response_free(response);
                        _bsf_client_sess_free(sess);
                        ogs_sbi_message_free(&message);
                        ogs_debug("taking event for OGS_EVENT_SBI_CLIENT");
                        return true;
                    }
                    break;
                DEFAULT
                END
                break;
            DEFAULT
            END

            ogs_sbi_message_free(&message);
            /* ogs_sbi_parse_response leaves allocated strings in the response->h that we need to free */
            {
                char *method = response->h.method; /* save this */
                response->h.method = NULL;
                ogs_sbi_header_free(&response->h);
                response->h.method = method;
            }
            ogs_debug("end OGS_EVENT_SBI_CLIENT");

            break;
        }    
        case OGS_EVENT_SBI_TIMER:
            ogs_assert(e);

            ogs_debug("Got timer event [%s]", ogs_timer_get_name(e->timer_id));
            switch(e->timer_id) {
            case OGS_TIMER_SBI_CLIENT_WAIT:
            {
                /* NRF connection may have timed out */
                /* the timer carries the id of the transaction, which may be gone */
                ogs_sbi_xact_t *xact = ogs_sbi_xact_find_by_id(OGS_POINTER_TO_UINT(e->sbi.data));
                bsf_client_sess_t *sess;
                char *ip;

                if (!xact) return false;

                /* Check if this is one of ours */
                sess = ogs_container_of(xact->sbi_object, bsf_client_sess_t, sbi);
                if (!_bsf_client_context_active_sessions_exists(sess)) return false;

                /* inform the callback of the error */
                ip = ogs_ipstrdup(sess->ue_address);
                ogs_error("Timed out trying to find PCF binding for %s", ip);
                _bsf_client_sess_retrieve_callback_call(sess, NULL);
                ogs_free(ip);

                /* destroy this transaction and BSF session */
                ogs_sbi_xact_remove(xact);
                _bsf_client_sess_free(sess);

                return true;
            }
            default:
                break;
            }
            break;
        case BSF_CLIENT_LOCAL_EVENT:
            return _bsf_client_local_process_event(e);
        default:
            break;
    }

    return false;    
}

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
