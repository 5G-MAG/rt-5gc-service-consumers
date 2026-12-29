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

#include "context.h"
#include "priv_tmgi.h"
#include "log.h"
#include "binding-indication.h"

#include "nmbsmf-tmgi-handle.h"

static void __do_tmgi_remove(cJSON *json, ogs_sbi_message_t *message);

/* Library Internals */
int _nmbsmf_tmgi_allocated(ogs_sbi_xact_t *xact, ogs_sbi_message_t *message)
{
    if (message->res_status >= 200 && message->res_status < 300) {
        if (!message->TmgiAllocated) {
            ogs_error("Expected TmgiAllocated structure in response not found");
            return OGS_ERROR;
        }

        if (!message->TmgiAllocated->tmgi_list || message->TmgiAllocated->tmgi_list->count < 1) {
            ogs_error("Missing or empty tmgiList in TmgiAllocated response");
            return OGS_ERROR;
        }

        time_t expiry_time = 0;
        if (message->TmgiAllocated->expiration_time) {
            ogs_time_t expiry_ogs_time;
            if (!ogs_sbi_time_from_string(&expiry_ogs_time, message->TmgiAllocated->expiration_time)) {
                ogs_warn("TmgiAllocated.expirationTime format not understood: %s", message->TmgiAllocated->expiration_time);
            } else {
                expiry_time = ogs_time_sec(expiry_ogs_time);
            }
        }

        OpenAPI_lnode_t *node;
        OpenAPI_list_for_each(message->TmgiAllocated->tmgi_list, node) {
            OpenAPI_tmgi_t *api_tmgi = (OpenAPI_tmgi_t*)node->data;
            if (!api_tmgi) {
                ogs_error("TmgiAllocated.tmgiList contains null entry");
                return OGS_ERROR;
            }
            _priv_tmgi_t *tmgi = _tmgi_find_matching_openapi_type(api_tmgi);
            if (!tmgi) {
                char *api_tmgi_str = ogs_msprintf("%s %s", api_tmgi->plmn_id->mcc, api_tmgi->plmn_id->mnc);
                if (api_tmgi->mbs_service_id) {
                    api_tmgi_str = ogs_mstrcatf(api_tmgi_str, ", mbs-service-id = %s", api_tmgi->mbs_service_id);
                }
                if (expiry_time) {
                    char *t = ogs_sbi_gmtime_string(ogs_time_from_sec(expiry_time));
                    api_tmgi_str = ogs_mstrcatf(api_tmgi_str, ", expires = %s", t);
                    ogs_free(t);
                }
                ogs_warn("Could not find new TMGI or existing TMGI matching %s", api_tmgi_str);
                ogs_free(api_tmgi_str);
                continue;
            }
            /* A TMGI that had no allocation is created by this response */
            bool was_allocated = tmgi->allocated;
            _tmgi_set_mbs_service_id(tmgi, api_tmgi->mbs_service_id);
            _tmgi_set_plmn(tmgi, (uint16_t)ogs_uint64_from_string_decimal((char *)api_tmgi->plmn_id->mcc),
                                 (uint16_t)ogs_uint64_from_string_decimal((char *)api_tmgi->plmn_id->mnc));
            _tmgi_set_expiry_time(tmgi, expiry_time);
            /* The Binding Indication of the response that allocated the TMGI is for it; the one of a refresh replaces it, and without one it has not changed.
             * Basis: 3GPP TS 29.500 V19.7.1, clauses 6.12.1 and 6.12.2. */
            _binding_indication_keep(&tmgi->routing_binding, message, NULL, !was_allocated);
            if (tmgi->callback) {
                tmgi->callback(_priv_tmgi_to_public(tmgi), OGS_OK, NULL, tmgi->callback_data);
            }
        }
    } else {
        cJSON *json = cJSON_Parse(xact->request->http.content);
        if (ogs_unlikely(!json)) {
            ogs_error("Original TmgiAllocate request JSON not recognised");
            return OGS_ERROR;
        }
        OpenAPI_tmgi_allocate_t *api_tmgi_allocate = OpenAPI_tmgi_allocate_parseFromJSON(json);
        if (ogs_unlikely(!api_tmgi_allocate)) {
            ogs_error("Original TmgiAllocate request not recognised");
            return OGS_ERROR;
        }
        OpenAPI_lnode_t *node;
        OpenAPI_list_for_each(api_tmgi_allocate->tmgi_list, node) {
            /* for each TMGI being refreshed */
            OpenAPI_tmgi_t *api_tmgi = (OpenAPI_tmgi_t*)node->data;
            if (ogs_unlikely(!api_tmgi)) continue;
            _priv_tmgi_t *tmgi = _tmgi_find_matching_openapi_type(api_tmgi);
            if (tmgi) {
                if (tmgi->callback) {
                    tmgi->callback(_priv_tmgi_to_public(tmgi), OGS_ERROR, message->ProblemDetails, tmgi->callback_data);
                }
            }
        }
        /* TODO: Also send errors back for api_tmgi_allocate->tmgi_number new TMGIs */
    }

    return OGS_OK;
}

int _nmbsmf_tmgi_deallocated(ogs_sbi_xact_t *xact, ogs_sbi_message_t *message)
{
    ogs_debug("nmbsmf_tmgi_deallocated");
    const char *tmgi_list_param = ogs_hash_get(xact->request->http.params, "tmgi-list", OGS_HASH_KEY_STRING);
    if (tmgi_list_param) {
        cJSON *json = cJSON_Parse(tmgi_list_param);
        if (json) {
            if (cJSON_IsArray(json)) {
                cJSON *elem;
                cJSON_ArrayForEach(elem, json) {
                    __do_tmgi_remove(elem, message);
                }
            } else if (cJSON_IsObject(json)) {
                __do_tmgi_remove(json, message);
            } else {
                char *str = cJSON_Print(json);
                ogs_error("tmgi-list structure not understood: %s", str);
                cJSON_free(str);
            }
            cJSON_Delete(json);
        }
    } else {
        ogs_warn("TMGI deallocate with no TMGI list");
    }
    return OGS_OK;
}

/*** private functions ***/

static void __do_tmgi_remove(cJSON *json, ogs_sbi_message_t *message)
{
    if (!json) return;

#if 0
    {
        char *str = cJSON_Print(json);
        ogs_debug("Remove TMGI matching %s", str);
        cJSON_free(str);
    }
#endif

    OpenAPI_tmgi_t *api_tmgi = OpenAPI_tmgi_parseFromJSON(json);
    _priv_tmgi_t *tmgi = _tmgi_find_matching_openapi_type(api_tmgi);
    if (tmgi) {
        if (message->res_status >= 200 && message->res_status < 300) {
            if (tmgi->callback) tmgi->callback(_priv_tmgi_to_public(tmgi), OGS_DONE, NULL, tmgi->callback_data);
        } else {
            if (tmgi->callback) tmgi->callback(_priv_tmgi_to_public(tmgi), OGS_ERROR, message->ProblemDetails, tmgi->callback_data);
        }
        if (tmgi->release_after_deallocate) {
            /* handed over by an MBS Session that no longer exists: nobody else holds it (_tmgi_free() takes it out of the context) */
            _tmgi_free(tmgi);
        } else {
            _context_remove_tmgi(tmgi);
        }
    } else {
        if (api_tmgi) {
            char *api_tmgi_str = ogs_msprintf("%s %s", api_tmgi->plmn_id->mcc, api_tmgi->plmn_id->mnc);
            if (api_tmgi->mbs_service_id) {
                api_tmgi_str = ogs_mstrcatf(api_tmgi_str, ", mbs-service-id = %s", api_tmgi->mbs_service_id);
            }
            ogs_warn("Could not find TMGI matching %s", api_tmgi_str);
            ogs_free(api_tmgi_str);
        } else {
            ogs_error("TMGI not understood");
        }
    }
    if (api_tmgi) OpenAPI_tmgi_free(api_tmgi);
}


/* vim:ts=8:sts=4:sw=4:expandtab:
 */
