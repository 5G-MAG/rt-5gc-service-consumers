/*
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2026 British Broadcasting Corporation
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */

#ifndef PCF_QOSMON_H
#define PCF_QOSMON_H

#include "ogs-sbi.h"

#include "pcf-service-consumer.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The subscription to QoS monitoring (TS 29.514 V19.8.0 clause 4.2.2.23.1) of a request: the entries of "events" (one for each type and
 * notification method), reqQosMonParams, qosMon, qosMonDatRate and congestMon are made in @subsc, which the caller has zeroed and given an empty
 * "events" list. Returns false, with the reason in @what, if the request is not valid. Release what was made with pcf_qos_monitoring_release().
 */
extern bool pcf_qos_monitoring_build(const pcf_qos_monitoring_request_t *request, OpenAPI_events_subsc_req_data_t *subsc, char *what, size_t what_size);
extern void pcf_qos_monitoring_release(OpenAPI_events_subsc_req_data_t *subsc);

/* The evSubsc of a media subcomponent for the request (the public wrappers of pcf-service-consumer.h): the notifUri is left to the library. */
extern void pcf_qos_monitoring_media_components_prepare(const char *notif_url, OpenAPI_list_t *components, bool rm);
/* The evSubsc of the media subcomponents of a request against the features: false, with the reason in @what, if one is not allowed. */
extern bool pcf_qos_monitoring_media_components_allowed(OpenAPI_list_t *components, bool rm, uint64_t features, uint64_t features_hi, char *what, size_t what_size);

/* Whether a subscription that the application gave holds QoS monitoring of its own (QOS_MONITORING entries or its attributes) */
extern bool pcf_qos_monitoring_given(const OpenAPI_events_subsc_req_data_t *subsc);

/*
 * Whether two entries of "events" are the same subscription: the same event, and for QOS_MONITORING also the same QoS monitoring parameter type (an
 * absent type is packet delay) and notification method, as clause 4.2.2.23.1 has an entry for each type and notification method.
 */
extern bool pcf_event_subscription_same_entry(const OpenAPI_af_event_subscription_t *a, const OpenAPI_af_event_subscription_t *b);

/* The QoS monitoring reports of a notification to the callback of the application session */
extern void pcf_qos_monitoring_notify(pcf_app_session_t *app_session, const OpenAPI_events_notification_t *notifications);

#ifdef __cplusplus
}
#endif

#endif /* PCF_QOSMON_H */
