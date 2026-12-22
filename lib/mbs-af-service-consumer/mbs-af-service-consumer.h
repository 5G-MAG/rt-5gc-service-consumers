#ifndef MBS_AF_SERVICE_CONSUMER_H
#define MBS_AF_SERVICE_CONSUMER_H
/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * MBS AF service consumer library.
 *
 * The messages that an Application Function (AF) exchanges with
 *  - the NEF, over the northbound APIs of TS 29.522 (Nnef_MBSTMGI, Nnef_MBSSession including the MBS Parameters
 *    Provisioning, Nnef_MBSUserService, Nnef_MBSUserDataIngestSession and Nnef_MBSGroupMessageDelivery), and
 *  - the PCF, over Npcf_MBSPolicyAuthorization of TS 29.537,
 * as request builders, response handlers and notification receivers. The library does not send anything itself: a
 * request is an ogs_sbi_request_t that the program hands to its SBI client, a response is the ogs_sbi_response_t that
 * the client returns. The data model is generated from the OpenAPI files of the specifications, and every body that is
 * built or received is checked against it.
 */

#include <stdbool.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "mbs-af-sc-schema.h"
#include "mbs-af-sc-generated.h"

#if defined(BUILD_MBS_AF_SC_LIB) && defined(__GNUC__) && __GNUC__ >= 4
#define MBS_AF_SC_API __attribute__ ((visibility ("default")))
#else
#define MBS_AF_SC_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* The size that is enough for the text of an error returned by the functions of this library */
#define MBS_AF_SC_ERR_LEN 384

typedef struct mbs_af_sc_result_s {
    int status;             /* HTTP status code of the response */
    bool success;           /* the status is a successful one for the operation and the body conforms to its type */
    bool redirect;          /* 307 or 308: the request is to be repeated at redirect_uri */
    bool problem;           /* the response carries a ProblemDetails */
    char *location;         /* Location header: the URI of a created resource, or the target of a redirect */
    char *resource_id;      /* last path segment of the Location of a 201 */
    char *redirect_uri;     /* Location of a 307 or 308 */
    char *cause;            /* "cause" of the ProblemDetails */
    char *detail;           /* "detail" of the ProblemDetails */
    cJSON *body;            /* the parsed body, which conforms to the type of the response; NULL if none */
    char error[MBS_AF_SC_ERR_LEN];  /* why the response is not accepted, empty if it is */
} mbs_af_sc_result_t;

/* Operations */
MBS_AF_SC_API const mbs_af_sc_op_t *mbs_af_sc_op_get(mbs_af_sc_op_id_t id);
MBS_AF_SC_API const mbs_af_sc_op_t *mbs_af_sc_op_find(const char *api, const char *operation_id);
MBS_AF_SC_API const mbs_af_sc_callback_t *mbs_af_sc_callback_get(mbs_af_sc_cb_id_t id);

/*
 * Build the request of an operation. The target is the apiRoot of the NEF or PCF (for the operations on a collection or
 * a custom operation) or the URI of the individual resource (for the operations on a resource below one: use the
 * Location returned when it was created). The body is checked against the data type of the operation and is not taken
 * over. Returns NULL, with the reason in err, if the request cannot be built.
 */
MBS_AF_SC_API ogs_sbi_request_t *mbs_af_sc_request_build(mbs_af_sc_op_id_t id, const char *target, const cJSON *body,
                                           char *err, size_t err_len);

/*
 * The same for an operation with query parameters: the object holds the parameters that are given, each under its
 * name. The value of a parameter that carries content (e.g. the MBS session identifier of the Nbsf_Management
 * Discovery request) is checked against the data type that the API gives it, and is sent as its percent-encoded JSON
 * text.
 */
MBS_AF_SC_API ogs_sbi_request_t *mbs_af_sc_request_build_query(mbs_af_sc_op_id_t id, const char *target,
                                           const cJSON *body, const cJSON *query, char *err, size_t err_len);

/* Does the string of supported features (hexadecimal, TS 29.571 clause 5.2.2) indicate support of the feature n? */
MBS_AF_SC_API bool mbs_af_sc_feature_supported(const char *supp_feat, int feature_number);

/*
 * A key for a new entry of a map of the API (the MBS Distribution Sessions of an MBS User Data Ingest Session, in
 * mbsDisSessInfos): the prefix and a number, such that no entry of the map that the AF last read has the key.
 * The result is to be freed with ogs_free().
 */
MBS_AF_SC_API char *mbs_af_sc_map_new_key(const cJSON *map, const char *prefix);

/* Add the access token that the NRF granted for the scope of the API (op->api_name) as an OAuth 2.0 bearer token */
MBS_AF_SC_API bool mbs_af_sc_request_set_bearer(ogs_sbi_request_t *request, const char *access_token);

/* The URI of an individual resource: the URI of its collection (apiRoot + API + path) plus the identifier */
MBS_AF_SC_API char *mbs_af_sc_resource_uri(mbs_af_sc_op_id_t creating_op, const char *api_root, const char *resource_id);

/*
 * The URI of the Individual MBS Session Subscription that was created together with an MBS session: the URI of the
 * Individual MBS Session resource (the Location of the creation response) with /subscriptions/{subscriptionId}
 * appended. The returned string is freed with ogs_free.
 */
MBS_AF_SC_API char *mbs_af_sc_session_subscription_uri(const char *session_uri, const char *subscription_id);

/*
 * Check a response to the request of an operation, and take it apart. The body of the request that the response
 * answers is given (it may be NULL), because what the response has to contain can depend on what was asked. The result
 * is freed with mbs_af_sc_result_free.
 */
MBS_AF_SC_API mbs_af_sc_result_t *mbs_af_sc_response_handle(mbs_af_sc_op_id_t id, const cJSON *request_body,
                                                           const ogs_sbi_response_t *response);
MBS_AF_SC_API void mbs_af_sc_result_free(mbs_af_sc_result_t *result);

/*
 * Receive a notification of the NEF or PCF on the notification URI of the AF. The checked body is returned in *body
 * (the caller frees it with cJSON_Delete) when the notification is accepted. The response to send back is returned: the
 * successful one of the callback, or the error status code that tells why the notification is refused.
 */
MBS_AF_SC_API ogs_sbi_response_t *mbs_af_sc_notification_receive(mbs_af_sc_cb_id_t id, const ogs_sbi_request_t *request,
                                                   cJSON **body);

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

#endif /* MBS_AF_SERVICE_CONSUMER_H */
