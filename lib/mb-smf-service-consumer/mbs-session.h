#ifndef _MB_SMF_MBS_SESSION_H_
#define _MB_SMF_MBS_SESSION_H_
/*****************************************************************************
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2025 British Broadcasting Corporation
 * Author(s): David Waring <david.waring2@bbc.co.uk>
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */
#include <stdint.h>

#include "ogs-core.h"

#include "macros.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Forward declarations */
typedef struct mb_smf_sc_associated_session_id_s mb_smf_sc_associated_session_id_t;
typedef struct mb_smf_sc_ext_mbs_service_area_s mb_smf_sc_ext_mbs_service_area_t;
typedef struct mb_smf_sc_mbs_service_area_s mb_smf_sc_mbs_service_area_t;
typedef struct mb_smf_sc_mbs_security_context_s mb_smf_sc_mbs_security_context_t;
typedef struct mb_smf_sc_mbs_service_area_groups_s mb_smf_sc_mbs_service_area_groups_t;
typedef struct mb_smf_sc_mbs_service_info_s mb_smf_sc_mbs_service_info_t;
typedef struct mb_smf_sc_mbs_session_s mb_smf_sc_mbs_session_t;
typedef struct mb_smf_sc_mbs_status_subscription_s mb_smf_sc_mbs_status_subscription_t;
typedef struct mb_smf_sc_ssm_addr_s mb_smf_sc_ssm_addr_t;
typedef struct mb_smf_sc_tmgi_s mb_smf_sc_tmgi_t;

typedef struct ogs_s_nssai_s ogs_s_nssai_t;
typedef struct ogs_sockaddr_s ogs_sockaddr_t;

/* Data types */

/** @defgroup mbs_session_class MBS Session management
 * @{
 */

/** MBS Service Type Enum
 *
 * The two types of MBS Service are Broadcast and Multicast. Broadcast will be sent to all UEs and Multicast is identified by
 * an SSM, which UEs can subscribe to.
 */
typedef enum {
    MBS_SERVICE_TYPE_BROADCAST, /**< Broadcast MBS Service */
    MBS_SERVICE_TYPE_MULTICAST  /**< Multicast MBS Service using an SSM */
} mb_smf_sc_mbs_service_type_e;

/** NR RedCap UE information of a broadcast MBS Session
 *
 * Whether the broadcast MBS Session is intended only for NR (e)RedCap UEs, only for UEs that are neither NR RedCap UEs nor
 * NR eRedCap UEs, or for any kind of UEs (the NrRedCapUeInfo of TS 29.571 clause 5.9.3.5).
 */
typedef enum {
    MBS_SESSION_NR_RED_CAP_UE_INFO_NONE = 0,       /**< Not given, nothing is sent */
    MBS_SESSION_NR_RED_CAP_UE_INFO_REDCAP_ONLY,    /**< `NR_REDCAP_UE_ONLY` */
    MBS_SESSION_NR_RED_CAP_UE_INFO_BOTH,           /**< `BOTH_NR_REDCAP_UE_AND_NON_REDCAP_UE` */
    MBS_SESSION_NR_RED_CAP_UE_INFO_NON_REDCAP_ONLY /**< `NON_REDCAP_UE_ONLY` */
} mb_smf_sc_nr_red_cap_ue_info_e;

/** Optional features of the Nmbsmf_MBSSession API (TS 29.532 clause 6.2.8), as the bits of the supportedFeatures mask
 */
typedef enum {
    MB_SMF_SC_FEATURE_MOCNS  = 0x01, /**< Feature 1, "MOCNS": the associatedSessionId attribute of broadcast MBS Sessions */
    MB_SMF_SC_FEATURE_REDCAP = 0x02  /**< Feature 2, "REDCAP": the nrRedCapUeInfo attribute of broadcast MBS Sessions */
} mb_smf_sc_mbs_session_feature_e;

/** MBS Session activity status enumeration
 */
typedef enum {
    MBS_SESSION_ACTIVITY_STATUS_NONE = 0,
    MBS_SESSION_ACTIVITY_STATUS_ACTIVE,
    MBS_SESSION_ACTIVITY_STATUS_INACTIVE
} mb_smf_sc_activity_status_e;

/** MBS Session creation/update/destruction callback
 *
 * This callback is used when an MBS Session create or update operation has either succeeded or failed or when the MBS Session is
 * destroyed.
 *
 * On creation, @p result will be `OGS_OK` when the creation succeeded, `OGS_ERROR` for an error during creation or `OGS_ETIMEOUT`
 * if the creation operation timed out. If the @p result is `OGS_ERROR` then a ProblemDetails associated with the error is passed
 * in the @p problem_details parameter.
 *
 * On update, @p result will be `OGS_OK` when the update succeeded, `OGS_ERROR` for an error during update or `OGS_ETIMEOUT` if the
 * update operation timed out. If the @p result is `OGS_ERROR` then a ProblemDetails associated with the error is passed in the
 * @p problem_details parameter.
 *
 * On destruction, @p result will be `OGS_DONE`.
 *
 * @param session The MBS Session object this callback is about.
 * @param result `OGS_OK` on creation, `OGS_ERROR` for a general error, `OGS_TIMEDOUT` for a timeout failure and `OGS_DONE` when
 *               the MBS Session is destroyed.
 * @param problem_details The ProblemDetails object associated with the error or `NULL` if no ProblemDetails are available.
 * @param data The value of @p data passed to mb_smf_sc_mbs_session_set_callback() when the callback was set.
 *
 * @see mb_smf_sc_mbs_session_set_callback()
 */
typedef void (*mb_smf_sc_mbs_session_result_cb)(mb_smf_sc_mbs_session_t *session, int result,
                                                const OpenAPI_problem_details_t *problem_details, void *data);

/**@{
 */
/** MBS Session creation/update/destruction callback type aliases
 *
 * These alias the callback function type for the create, update and delete operations.
 * The `mb_smf_sc_mbs_session_create_result_cb` type is kept for backward compatibility.
 */
typedef mb_smf_sc_mbs_session_result_cb mb_smf_sc_mbs_session_create_result_cb;
typedef mb_smf_sc_mbs_session_result_cb mb_smf_sc_mbs_session_update_result_cb;
typedef mb_smf_sc_mbs_session_result_cb mb_smf_sc_mbs_session_delete_result_cb;
/**@}
 */

/** MBS Session callback data free function type
 *
 * If provided, a function of this prototype is called to free the @a data provided when setting the callback function.
 * This function is only called if @a data was not `NULL` and the same @a data pointer has been freed for all callback operations.
 */
typedef void (*mb_smf_sc_mbs_session_cb_data_free_fn)(void *data);

/** MBS Session
 *
 * This holds the public parts of the MBS Session Object.
 */
typedef struct mb_smf_sc_mbs_session_s {
    mb_smf_sc_mbs_service_type_e service_type; /**< Service type, broadcast or multicast */
    mb_smf_sc_ssm_addr_t *ssm;         /**< SSM for this session, NULL if no SSM assigned */
    mb_smf_sc_tmgi_t *tmgi;            /**< TMGI for this session, NULL if no TMGI assigned */
    ogs_sockaddr_t *mb_upf_udp_tunnel; /**< Tunnel address assigned by the MB-UPF for this session */
    bool tunnel_req;                   /**< Tunnel required, true to ask the MB-SMF for a UDP tunnel if mb_upf_udp_tunnel is NULL */
    bool tmgi_req;                     /**< Request a TMGI be allocated, must be false if tmgi is not `NULL` */
    bool deallocate_tmgi_on_delete;    /**< `true` to have the TMGI of this session de-allocated at the MB-SMF once the MB-SMF has
                                        *   released the session (the TMGI de-allocation that may follow an MBS Session Deletion).
                                        *   Leave it `false` where the TMGI is also used by other MBS Sessions, e.g. the sessions
                                        *   for the other MBS service areas of a location dependent service. */
    bool location_dependent;           /**< `true` if this MBS Session is location dependent */
    bool any_ue_ind;                   /**< `true` if this MBS Session is for any UE */
    bool contact_pcf_ind;              /**< `true` if the MB-SMF should contact the PCF during an update of this MBS Session */
    uint16_t *area_session_id;         /**< The Area Session Identifier when location_dependent is true */
    uint16_t *area_session_policy_id;  /**< The Area Session Policy ID that the PCF assigned to a location dependent MBS Session, which the consumer
                                        *   gives in the Create request when it has obtained it from the PCF, `NULL` for none. */
    mb_smf_sc_mbs_service_area_t *mbs_service_area; /**< The optional MBS Service Area */
    mb_smf_sc_ext_mbs_service_area_t *ext_mbs_service_area; /**< The optional External MBS Service Area */
    mb_smf_sc_mbs_service_area_t *red_mbs_service_area; /**< The reduced MBS Service Area the MB-SMF created the session
                                                         *   with, `NULL` unless the MB-SMF trimmed @a mbs_service_area to
                                                         *   fit its own MB-SMF service area. Supplied by the MB-SMF and
                                                         *   never sent by this library: setting it has no effect. */
    mb_smf_sc_mbs_service_area_groups_t *area_groups; /**< The groups of @a mbs_service_area, one per MB-SMF, when the create of the
                                                       *   session was refused because no single MB-SMF covers the area (the cause
                                                       *   MBS_SERVICE_AREA_TOO_LARGE); `NULL` otherwise. Supplied by the library
                                                       *   and owned by the session: setting it has no effect. */
    char *dnn;                         /**< The network name that this MBS Session is for */
    ogs_s_nssai_t *snssai;             /**< The S-NSSAI that this MBS Session is for */
    ogs_time_t *start_time;            /**< The time at which the MBS Session activates */
    ogs_time_t *termination_time;      /**< The time at which the MBS Session will deactivate */
    mb_smf_sc_mbs_service_info_t *mbs_service_info; /**< The media components and QoS parameters for the MBS Session */
    mb_smf_sc_activity_status_e activity_status; /**< The activity status of a multicast MBS Session (service_type == multicast) */
    ogs_list_t mbs_fsa_ids;            /**< The MBS FSA Ids list for a broadcast MBS Session (service_type == broadcast) */
    mb_smf_sc_associated_session_id_t *associated_session_id; /**< The Associated Session Id of a broadcast MBS Session (feature MOCNS) */
    mb_smf_sc_nr_red_cap_ue_info_e nr_red_cap_ue_info; /**< The NR RedCap UE information of a broadcast MBS Session (feature
                                                        *   REDCAP), `MBS_SESSION_NR_RED_CAP_UE_INFO_NONE` for none. It is sent
                                                        *   in the Create request, and in an Update only where the MB-SMF has
                                                        *   confirmed the feature in @a supported_features. */
    uint32_t supported_features;       /**< The features of Nmbsmf_MBSSession (mb_smf_sc_mbs_session_feature_e) that the MB-SMF
                                        *   confirmed in the Create response, 0 until then. Set by the library: setting it has
                                        *   no effect. */
    uint64_t *nid;                     /**< The Network Identifier (44 bits) of the SNPN that the MBS Session belongs to, `NULL` for a
                                        *   PLMN. It is sent in the MBS Session ID with the TMGI or the SSM, and set from the MBS Session ID
                                        *   of the Create response when the MB-SMF gives one. */
    mb_smf_sc_mbs_security_context_t *mbs_security_context; /**< The multicast session security context (MSK and MTK with their identifiers) of a
                                                             *   multicast MBS Session, `NULL` for none. It is sent in the Create request, and in an
                                                             *   Update where it is another one. Owned by the session. */
} mb_smf_sc_mbs_session_t;

/* mb_smf_sc_mbs_session Type functions */

/** Create an empty MBS Session
 * @memberof mb_smf_sc_mbs_session_s
 * @static
 * @public
 *
 * @return A new, empty, MBS Session.
 */
MB_SMF_CLIENT_API mb_smf_sc_mbs_session_t *mb_smf_sc_mbs_session_new();

/** Create an MBS Session using an IPv4 SSM
 * @memberof mb_smf_sc_mbs_session_s
 * @static
 * @public
 *
 * @param source The IPv4 source address for the SSM.
 * @param dest The IPv4 destination address for the SSM.
 *
 * @return A new multicast MBS Session using the IPv4 SSM defined by @p source and @p dest.
 */
MB_SMF_CLIENT_API mb_smf_sc_mbs_session_t *mb_smf_sc_mbs_session_new_ipv4(const struct in_addr *source, const struct in_addr *dest);

/** Create an MBS Session using an IPv6 SSM
 * @memberof mb_smf_sc_mbs_session_s
 * @static
 * @public
 *
 * @param source The IPv6 source address for the SSM.
 * @param dest The IPv6 destination address for the SSM.
 *
 * @return A new multicast MBS Session using the IPv6 SSM defined by @p source and @p dest.
 */
MB_SMF_CLIENT_API mb_smf_sc_mbs_session_t *mb_smf_sc_mbs_session_new_ipv6(const struct in6_addr *source, const struct in6_addr *dest);

/** Destroy an MBS Session
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * @param session The MBS Session to destroy.
 */
MB_SMF_CLIENT_API void mb_smf_sc_mbs_session_delete(mb_smf_sc_mbs_session_t *session);

/** Set the TMGI
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * This sets the TMGI that identifies this MBS Session. Pass `NULL` in @p tmgi to unset the TMGI. If a TMGI is set then the
 * @ref mb_smf_sc_mbs_session_s::tmgi_req "TMGI request flag" is cleared. The
 * @ref mb_smf_sc_mbs_session_s::tmgi_req "TMGI request flag" and setting a TMGI are mutually exclusive.
 * This will also direct further MBS Session communications towards the MB-SMF that allocated the TMGI.
 *
 * @param session The MBS Session to set the TMGI for.
 * @param tmgi The TMGI to set.
 *
 * @return `true` if setting the TMGI was successful.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_tmgi(mb_smf_sc_mbs_session_t *session, mb_smf_sc_tmgi_t *tmgi);

/** Add a notification subscription
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * Adds a notification subscription to an MBS Session. Note this just adds the subscription to the internal model, you must call
 * either mb_smf_sc_mbs_session_push_changes() or mb_smf_sc_mbs_session_push_all_changes() to send the subscription requests to the
 * MB-SMF.
 *
 * @param session The MBS Session to add the subscription to.
 * @param subscription The subscription to add.
 *
 * @return `true` if the subscription was successfully added.
 *
 * @see mb_smf_sc_mbs_session_push_changes()
 * @see mb_smf_sc_mbs_session_push_all_changes()
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_add_subscription(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_status_subscription_t *subscription);

/** Remove a notification subscription
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * Removes a notification subscription from an MBS Session. Note this just removes the notification from the internal model, you
 * must call either mb_smf_sc_mbs_session_push_changes() or mb_smf_sc_mbs_session_push_all_changes() to send the subscription
 * removal to the MB-SMF. If the subscription request has never been sent to the MB-SMF then this just removes the subscription
 * from the internal model and there is no need to use mb_smf_sc_mbs_session_push_changes() or
 * mb_smf_sc_mbs_session_push_all_changes(). If the subscription has been registered at the MB-SMF, then this will mark the
 * subscription as pending deletion for the next call to mb_smf_sc_mbs_session_push_changes() or
 * mb_smf_sc_mbs_session_push_all_changes(). The @p subscription will be deleted once removed.
 *
 * @param session The MBS Session to remove the subscription from.
 * @param subscription The subscription to remove.
 *
 * @return `true` if the subscription was successfully removed or marked as pending delete.
 *
 * @see mb_smf_sc_mbs_session_push_changes()
 * @see mb_smf_sc_mbs_session_push_all_changes()
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_remove_subscription(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_status_subscription_t *subscription);

/** Find an active MBS Session status subscription by subscription id
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * @param session The MBS Session to find the subscription in.
 * @param subscription_id The subscription id of the subscription to find.
 *
 * @return The subscription matching @p subscription_id or `NULL` if the subscription could not be found.
 */
MB_SMF_CLIENT_API mb_smf_sc_mbs_status_subscription_t *mb_smf_sc_mbs_session_find_subscription(const mb_smf_sc_mbs_session_t *session, const char *subscription_id);

/** Find an active MBS Session status subscription by correlation id
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * This will find the first subscription matching the @p correlation_id.
 *
 * @param session The MBS Session to find the subscription in.
 * @param correlation_id The correlation id of the subscription to find.
 *
 * @return The first subscription matching @p correlation_id or `NULL` if no subscription could not be found.
 */
MB_SMF_CLIENT_API mb_smf_sc_mbs_status_subscription_t *mb_smf_sc_mbs_session_find_subscription_by_correlation(const mb_smf_sc_mbs_session_t *session, const char *correlation_id);

/** Set all callbacks for the MBS Session
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * The callback will be called for the MBS Session when the result of a create or update attempt on the MB-SMF is received, or when
 * the MBS Session is deleted.
 *
 * @param session The MBS Session to set the callback for.
 * @param callback The callback to set.
 * @param data The @a data parameter to call the callback with.
 *
 * @return `true` if the callback is updated successfully.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_callback(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data);

/** Set the create callback for the MBS Session
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * The callback will be called for the MBS Session when the result of a create attempt on the MB-SMF is received.
 *
 * @param session The MBS Session to set the callback for.
 * @param callback The callback to set.
 * @param data The @a data parameter to call the callback with.
 *
 * @return `true` if the callback is updated successfully.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_create_callback(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data);

/** Set the update callback for the MBS Session
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * The callback will be called for the MBS Session when the result of an update attempt on the MB-SMF is received.
 *
 * @param session The MBS Session to set the callback for.
 * @param callback The callback to set.
 * @param data The @a data parameter to call the callback with.
 *
 * @return `true` if the callback is updated successfully.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_update_callback(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data);

/** Set the delete callback for the MBS Session
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * The callback will be called for the MBS Session when the session is deleted.
 *
 * @param session The MBS Session to set the callback for.
 * @param callback The callback to set.
 * @param data The @a data parameter to call the callback with.
 *
 * @return `true` if the callback is updated successfully.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_delete_callback(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data);

/** Set all callbacks for the MBS Session (with data free function)
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * The callback will be called for the MBS Session when the result of a create or update attempt on the MB-SMF is received, or when
 * the MBS Session is deleted.
 *
 * @param session The MBS Session to set the callback for.
 * @param callback The callback to set.
 * @param data The @a data parameter to call the callback with.
 * @param data_free_function The function to call to free @a data when it is no longer needed.
 *
 * @return `true` if the callback is updated successfully.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_callback_with_freefn(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data, mb_smf_sc_mbs_session_cb_data_free_fn data_free_function);

/** Set the create callback for the MBS Session (with data free function)
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * The callback will be called for the MBS Session when the result of a create attempt on the MB-SMF is received.
 *
 * @param session The MBS Session to set the callback for.
 * @param callback The callback to set.
 * @param data The @a data parameter to call the callback with.
 * @param data_free_function The function to call to free @a data when it is no longer needed.
 *
 * @return `true` if the callback is updated successfully.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_create_callback_with_freefn(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data, mb_smf_sc_mbs_session_cb_data_free_fn data_free_function);

/** Set the update callback for the MBS Session (with data free function)
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * The callback will be called for the MBS Session when the result of an update attempt on the MB-SMF is received.
 *
 * @param session The MBS Session to set the callback for.
 * @param callback The callback to set.
 * @param data The @a data parameter to call the callback with.
 * @param data_free_function The function to call to free @a data when it is no longer needed.
 *
 * @return `true` if the callback is updated successfully.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_update_callback_with_freefn(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data, mb_smf_sc_mbs_session_cb_data_free_fn data_free_function);

/** Set the delete callback for the MBS Session (with data free function)
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * The callback will be called for the MBS Session when the session is deleted.
 *
 * @param session The MBS Session to set the callback for.
 * @param callback The callback to set.
 * @param data The @a data parameter to call the callback with.
 * @param data_free_function The function to call to free @a data when it is no longer needed.
 *
 * @return `true` if the callback is updated successfully.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_set_delete_callback_with_freefn(mb_smf_sc_mbs_session_t *session, mb_smf_sc_mbs_session_result_cb callback, void *data, mb_smf_sc_mbs_session_cb_data_free_fn data_free_function);

/** Get the resource ID for the MBS Session at the MB-SMF
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * @param session The MBS Session to get the resource ID for.
 * @return The MBS Session resource ID, as provided by the MB-SMF, or `NULL` if the MBS Session has not been created yet.
 */
MB_SMF_CLIENT_API const char *mb_smf_sc_mbs_session_get_resource_id(const mb_smf_sc_mbs_session_t *session);

/** Push pending changes to an MBS Session
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * This will send any pending changes for the MBS Session to the MB-SMF. This may create or delete MBS Sessions and their
 * notification subscriptions.
 *
 * @param session The MBS Session to commit to the MB-SMF.
 *
 * @return `true` if changes were sent for the MBS Session itself, whose result is then reported through its
 *         create, update or delete callback; `false` if the MBS Session was unchanged, even where changes to its
 *         notification subscriptions were sent.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_push_changes(mb_smf_sc_mbs_session_t *session);

/** Push pending changes for all MBS Sessions known to the library
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * This will send any pending changes for all MBS Session to the MB-SMF. This may create or delete MBS Sessions and their
 * notification subscriptions.
 *
 * @return `true` if changes were sent.
 */
MB_SMF_CLIENT_API bool mb_smf_sc_mbs_session_push_all_changes();

/** Create an OpenAPI MbsSessionId
 * @memberof mb_smf_sc_mbs_session_s
 * @public
 *
 * Creates a new OpenAPI MbsSessionId object for this MBS Session. It is the callers responsibility to ensure
 * OpenAPI_mbs_session_id_free() is called with the returned pointer when the object is finished with.
 *
 * @param session The MBS Session to get the MbsSessionId from.
 *
 * @return A new OpenAPI MbsSessionId object with the MBS Session Id for this MBS Session.
 */
MB_SMF_CLIENT_API OpenAPI_mbs_session_id_t *mb_smf_sc_mbs_session_create_mbs_session_id(mb_smf_sc_mbs_session_t *session);

/**@}*/

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

#endif /* _MB_SMF_MBS_SESSION_H_ */
