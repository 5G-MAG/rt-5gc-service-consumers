/*
 * License: 5G-MAG Public License (v1.0)
 * Copyright: (C) 2026 British Broadcasting Corporation
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 */

#include <stdio.h>

#include "ogs-sbi.h"

#include "pcf-service-consumer.h"
#include "pcf-client.h"
#include "pcf-qosmon.h"
#include "pcf-evsubsc.h"

void pcf_qos_monitoring_param_init(pcf_qos_monitoring_param_t *param, pcf_qos_monitoring_type_t type)
{
    if (!param) return;
    memset(param, 0, sizeof(*param));
    param->type = type;
    param->wait_time = param->rep_period = -1;
    param->thresh_dl = param->thresh_ul = param->thresh_rp = -1;
}

static void add_param(OpenAPI_list_t *list, OpenAPI_requested_qos_monitoring_parameter_e value)
{
    OpenAPI_list_add(list, (void *)(intptr_t)value);
}

/* One AfEventSubscription of QOS_MONITORING for the notification method (clause 4.2.2.23.1 items 1 to 5) */
static void add_event(OpenAPI_list_t *events, const pcf_qos_monitoring_param_t *p, OpenAPI_af_notif_method_e method)
{
    OpenAPI_af_event_subscription_t *e = ogs_calloc(1, sizeof(*e));

    ogs_assert(e);
    e->event = OpenAPI_npcf_af_event_QOS_MONITORING;
    e->notif_method = method;
    /*
     * TS 29.514 V19.8.0 table 5.6.2.10-1, qosMonParamType: "It may be omitted when the QoS monitoring parameter is Packet Delay, otherwise it shall be
     * provided when the "EnQoSMon" feature is supported", and clause 4.2.2.23.1, for the EnQoSMon feature: the consumer "shall include an entry of the
     * "AfEventSubscription" data type per QoS monitoring parameter, with: ... the requested QoS monitoring parameter type within the "qosMonParamType"
     * attribute". The type is sent for the packet delay too: the library offers feature 61, and what the library offers applies to the create as
     * it does for the data rate and the congestion information.
     */
    if (p->type == PCF_QOS_MONITORING_PACKET_DELAY) e->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_PACKET_DELAY;
    else if (p->type == PCF_QOS_MONITORING_DATA_RATE) e->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_DATA_RATE;
    else if (p->type == PCF_QOS_MONITORING_CONGESTION) e->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_CONGESTION;
    if (method == OpenAPI_af_notif_method_EVENT_DETECTION && p->wait_time >= 0) { e->is_wait_time = true; e->wait_time = p->wait_time; }
    /*
     * Implementation choice, a reading: one repPeriod of the request goes to the entry of each notification method. Table 5.6.2.10-1, repPeriod: "Indicates
     * the time interval between successive event notifications. It is supplied for notification method "PERIODIC". If the feature
     * "PacketDelayFailureReport" is supported, it also indicates the time interval at which a measurement failure needs to be reported if no measurement
     * result is provided. It is supplied for notification methods "PERIODIC" and "EVENT_DETECTION"."
     */
    if (p->rep_period >= 0) { e->is_rep_period = true; e->rep_period = p->rep_period; }
    OpenAPI_list_add(events, e);
}

static bool fail(char *what, size_t size, const char *text)
{
    if (what && size) snprintf(what, size, "%s", text);
    return false;
}

bool pcf_qos_monitoring_build(const pcf_qos_monitoring_request_t *request, OpenAPI_events_subsc_req_data_t *subsc, char *what, size_t what_size)
{
    int i, j;

    if (!request || !subsc || !subsc->events) return fail(what, what_size, "no QoS monitoring request");
    if (request->num_params < 1 || request->num_params > 3 || !request->params) return fail(what, what_size, "QoS monitoring needs 1 to 3 entries");

    /* all is checked before anything is made: nothing is left to release when the request is refused */
    for (i = 0; i < request->num_params; i++) {
        const pcf_qos_monitoring_param_t *p = &request->params[i];

        if (p->type != PCF_QOS_MONITORING_PACKET_DELAY && p->type != PCF_QOS_MONITORING_DATA_RATE && p->type != PCF_QOS_MONITORING_CONGESTION)
            return fail(what, what_size, "QoS monitoring type unknown");
        for (j = 0; j < i; j++)
            if (request->params[j].type == p->type) return fail(what, what_size, "QoS monitoring type given twice");
        if (!p->dl && !p->ul && !p->rt) return fail(what, what_size, "QoS monitoring without a direction");
        if (p->rt && p->type != PCF_QOS_MONITORING_PACKET_DELAY) return fail(what, what_size, "round trip is for packet delay only");
        if (!p->event_detection && !p->periodic) return fail(what, what_size, "QoS monitoring without a notification method");
        /* clause 4.2.2.23.1 note 2: for congestion information the notification method can only be EVENT_DETECTION */
        if (p->type == PCF_QOS_MONITORING_CONGESTION && p->periodic) return fail(what, what_size, "congestion information is for EVENT_DETECTION only");
        if (p->periodic && p->rep_period < 0) return fail(what, what_size, "PERIODIC needs repPeriod");
        if (p->rate_thresh_dl && !ogs_sbi_bitrate_from_string((char *)p->rate_thresh_dl)) return fail(what, what_size, "repThreshDatRateDl is not a BitRate");
        if (p->rate_thresh_ul && !ogs_sbi_bitrate_from_string((char *)p->rate_thresh_ul)) return fail(what, what_size, "repThreshDatRateUl is not a BitRate");
    }

    for (i = 0; i < request->num_params; i++) {
        const pcf_qos_monitoring_param_t *p = &request->params[i];
        OpenAPI_qos_monitoring_information_t *info = NULL;

        /* reqQosMonParams: the parameters of all the types */
        if (!subsc->req_qos_mon_params) subsc->req_qos_mon_params = OpenAPI_list_create();
        if (p->type == PCF_QOS_MONITORING_PACKET_DELAY) {
            if (p->dl) add_param(subsc->req_qos_mon_params, OpenAPI_requested_qos_monitoring_parameter_DOWNLINK);
            if (p->ul) add_param(subsc->req_qos_mon_params, OpenAPI_requested_qos_monitoring_parameter_UPLINK);
            if (p->rt) add_param(subsc->req_qos_mon_params, OpenAPI_requested_qos_monitoring_parameter_ROUND_TRIP);
        } else if (p->type == PCF_QOS_MONITORING_DATA_RATE) {
            if (p->dl) add_param(subsc->req_qos_mon_params, OpenAPI_requested_qos_monitoring_parameter_DOWNLINK_DATA_RATE);
            if (p->ul) add_param(subsc->req_qos_mon_params, OpenAPI_requested_qos_monitoring_parameter_UPLINK_DATA_RATE);
        } else {
            if (p->dl) add_param(subsc->req_qos_mon_params, OpenAPI_requested_qos_monitoring_parameter_DOWNLINK_CONGESTION);
            if (p->ul) add_param(subsc->req_qos_mon_params, OpenAPI_requested_qos_monitoring_parameter_UPLINK_CONGESTION);
        }

        /* an entry for each notification method (clause 4.2.2.23.1: "more than one AfEventSubscription ... if more than one notification method is required") */
        if (p->event_detection) add_event(subsc->events, p, OpenAPI_af_notif_method_EVENT_DETECTION);
        if (p->periodic) add_event(subsc->events, p, OpenAPI_af_notif_method_PERIODIC);

        /* the thresholds apply to the event detection and to the directions that are monitored (the QosMonitoringInformation tables: "only applicable when ...") */
        if (!p->event_detection) continue;
        info = ogs_calloc(1, sizeof(*info));
        ogs_assert(info);
        if (p->type == PCF_QOS_MONITORING_PACKET_DELAY) {
            if (p->dl && p->thresh_dl >= 0) { info->is_rep_thresh_dl = true; info->rep_thresh_dl = p->thresh_dl; }
            if (p->ul && p->thresh_ul >= 0) { info->is_rep_thresh_ul = true; info->rep_thresh_ul = p->thresh_ul; }
            if (p->rt && p->thresh_rp >= 0) { info->is_rep_thresh_rp = true; info->rep_thresh_rp = p->thresh_rp; }
            subsc->qos_mon = info;
        } else if (p->type == PCF_QOS_MONITORING_DATA_RATE) {
            if (p->dl && p->rate_thresh_dl) info->rep_thresh_dat_rate_dl = ogs_strdup(p->rate_thresh_dl);
            if (p->ul && p->rate_thresh_ul) info->rep_thresh_dat_rate_ul = ogs_strdup(p->rate_thresh_ul);
            subsc->qos_mon_dat_rate = info;
        } else {
            if (p->dl && p->thresh_dl >= 0) { info->is_con_thresh_dl = true; info->con_thresh_dl = p->thresh_dl; }
            if (p->ul && p->thresh_ul >= 0) { info->is_con_thresh_ul = true; info->con_thresh_ul = p->thresh_ul; }
            subsc->congest_mon = info;
        }
    }
    return true;
}

OpenAPI_events_subsc_req_data_t *pcf_qos_monitoring_subscription_create(const pcf_qos_monitoring_request_t *request, char *what, size_t what_size)
{
    OpenAPI_events_subsc_req_data_t *subsc = ogs_calloc(1, sizeof(*subsc));

    ogs_assert(subsc);
    subsc->events = OpenAPI_list_create();
    ogs_assert(subsc->events);
    if (!pcf_qos_monitoring_build(request, subsc, what, what_size)) {
        pcf_qos_monitoring_release(subsc);
        ogs_free(subsc);
        return NULL;
    }
    return subsc;
}

void pcf_qos_monitoring_subscription_free(OpenAPI_events_subsc_req_data_t *subsc)
{
    if (!subsc) return;
    OpenAPI_events_subsc_req_data_free(subsc);
}

void pcf_qos_monitoring_release(OpenAPI_events_subsc_req_data_t *subsc)
{
    OpenAPI_lnode_t *node = NULL;

    if (!subsc) return;
    if (subsc->events) {
        OpenAPI_list_for_each(subsc->events, node)
            ogs_free(node->data);
        OpenAPI_list_free(subsc->events);
        subsc->events = NULL;
    }
    if (subsc->req_qos_mon_params) { OpenAPI_list_free(subsc->req_qos_mon_params); subsc->req_qos_mon_params = NULL; }
    if (subsc->qos_mon) { OpenAPI_qos_monitoring_information_free(subsc->qos_mon); subsc->qos_mon = NULL; }
    if (subsc->qos_mon_dat_rate) { OpenAPI_qos_monitoring_information_free(subsc->qos_mon_dat_rate); subsc->qos_mon_dat_rate = NULL; }
    if (subsc->congest_mon) { OpenAPI_qos_monitoring_information_free(subsc->congest_mon); subsc->congest_mon = NULL; }
}

bool pcf_qos_monitoring_given(const OpenAPI_events_subsc_req_data_t *subsc)
{
    OpenAPI_lnode_t *node = NULL;

    if (!subsc) return false;
    if (subsc->req_qos_mon_params || subsc->qos_mon || subsc->qos_mon_dat_rate || subsc->congest_mon || subsc->is_avrg_wndw) return true;
    OpenAPI_list_for_each(subsc->events, node) {
        const OpenAPI_af_event_subscription_t *event = node->data;

        if (event && event->event == OpenAPI_npcf_af_event_QOS_MONITORING) return true;
    }
    return false;
}

bool pcf_event_subscription_same_entry(const OpenAPI_af_event_subscription_t *a, const OpenAPI_af_event_subscription_t *b)
{
    OpenAPI_qos_monitoring_param_type_e ta, tb;

    if (a->event != b->event) return false;
    if (a->event != OpenAPI_npcf_af_event_QOS_MONITORING) return true;
    ta = a->qos_mon_param_type == OpenAPI_qos_monitoring_param_type_NULL ? OpenAPI_qos_monitoring_param_type_PACKET_DELAY : a->qos_mon_param_type;
    tb = b->qos_mon_param_type == OpenAPI_qos_monitoring_param_type_NULL ? OpenAPI_qos_monitoring_param_type_PACKET_DELAY : b->qos_mon_param_type;
    return ta == tb && a->notif_method == b->notif_method;
}

/* The numbers of a list of integers that the model keeps as doubles */
static int *numbers_of(const OpenAPI_list_t *list, int *count)
{
    OpenAPI_lnode_t *node = NULL;
    int *numbers;
    int n = 0;

    *count = 0;
    if (!list || !list->count) return NULL;
    numbers = ogs_calloc(list->count, sizeof(*numbers));
    ogs_assert(numbers);
    OpenAPI_list_for_each((OpenAPI_list_t *)list, node)
        if (node->data) numbers[n++] = (int)*(double *)node->data;
    *count = n;
    return numbers;
}

/* One entry of the notification as a report of the type; false if it holds none of the attributes of the type (clause 4.2.5.14) */
static bool report_of(pcf_qos_monitoring_type_t type, const OpenAPI_qos_monitoring_report_t *r, pcf_qos_monitoring_report_t *report,
                      int *buffers[6])
{
    memset(report, 0, sizeof(*report));
    report->type = type;
    report->flows = r->flows && r->flows->count ? r->flows : NULL;
    if (type == PCF_QOS_MONITORING_PACKET_DELAY) {
        buffers[0] = numbers_of(r->ul_delays, &report->num_ul_delays);
        buffers[1] = numbers_of(r->dl_delays, &report->num_dl_delays);
        buffers[2] = numbers_of(r->rt_delays, &report->num_rt_delays);
        report->ul_delays = buffers[0];
        report->dl_delays = buffers[1];
        report->rt_delays = buffers[2];
        if (r->is_pdmf) { report->has_pdmf = true; report->pdmf = r->pdmf; }
        return report->num_ul_delays || report->num_dl_delays || report->num_rt_delays || report->has_pdmf;
    }
    if (type == PCF_QOS_MONITORING_DATA_RATE) {
        if (r->ul_data_rate) { report->ul_data_rate = r->ul_data_rate; report->ul_data_rate_bps = ogs_sbi_bitrate_from_string(r->ul_data_rate); }
        if (r->dl_data_rate) { report->dl_data_rate = r->dl_data_rate; report->dl_data_rate_bps = ogs_sbi_bitrate_from_string(r->dl_data_rate); }
        return report->ul_data_rate || report->dl_data_rate;
    }
    buffers[4] = numbers_of(r->ul_con_info, &report->num_ul_con_info);
    buffers[5] = numbers_of(r->dl_con_info, &report->num_dl_con_info);
    report->ul_con_info = buffers[4];
    report->dl_con_info = buffers[5];
    return report->num_ul_con_info || report->num_dl_con_info;
}

static void deliver(pcf_app_session_t *app_session, pcf_qos_monitoring_type_t type, const OpenAPI_list_t *reports)
{
    OpenAPI_lnode_t *node = NULL;

    OpenAPI_list_for_each((OpenAPI_list_t *)reports, node) {
        const OpenAPI_qos_monitoring_report_t *r = node->data;
        pcf_qos_monitoring_report_t report;
        int *buffers[6] = { NULL, NULL, NULL, NULL, NULL, NULL };
        int k;

        if (!r) continue;
        if (report_of(type, r, &report, buffers))
            app_session->qos_monitoring.callback(app_session, &report, app_session->qos_monitoring.user_data);
        for (k = 0; k < 6; k++) ogs_free(buffers[k]);
    }
}

void pcf_qos_monitoring_notify(pcf_app_session_t *app_session, const OpenAPI_events_notification_t *notifications)
{
    if (!app_session || !notifications || !app_session->qos_monitoring.callback) return;
    deliver(app_session, PCF_QOS_MONITORING_PACKET_DELAY, notifications->qos_mon_reports);
    deliver(app_session, PCF_QOS_MONITORING_DATA_RATE, notifications->qos_mon_dat_rate_reps);
    deliver(app_session, PCF_QOS_MONITORING_CONGESTION, notifications->congest_reports);
}

/*
 * The evSubsc of the media subcomponents (TS 29.514 V19.8.0 clause 4.2.2.23.2: "the NF service consumer shall include the service information within
 * the "medSubComps" attribute and the QoS monitoring subscription information for the indicated flows within the "evSubsc" attribute"): the notifUri
 * is that of the application session when the application gave none (clause 5.6.2.8: "the PCF shall use the value of the "notifUri" attribute
 * included within the "evSubsc" attribute in the "MediaSubComponent" data type as target URI of the HTTP POST request for that specific event
 * notification").
 */
void pcf_qos_monitoring_media_components_prepare(const char *notif_url, OpenAPI_list_t *components, bool rm)
{
    OpenAPI_lnode_t *node = NULL, *sub_node = NULL;

    if (!notif_url) return;
    OpenAPI_list_for_each(components, node) {
        OpenAPI_map_t *map = node->data;
        OpenAPI_list_t *subs;

        if (!map || !map->value) continue;
        subs = rm ? ((OpenAPI_media_component_rm_t *)map->value)->med_sub_comps : ((OpenAPI_media_component_t *)map->value)->med_sub_comps;
        OpenAPI_list_for_each(subs, sub_node) {
            OpenAPI_map_t *sub_map = sub_node->data;
            char **uri;

            if (!sub_map || !sub_map->value) continue;
            if (rm) {
                OpenAPI_media_sub_component_rm_t *sub = sub_map->value;

                uri = sub->ev_subsc ? &sub->ev_subsc->notif_uri : NULL;
            } else {
                OpenAPI_media_sub_component_t *sub = sub_map->value;

                uri = sub->ev_subsc ? &sub->ev_subsc->notif_uri : NULL;
            }
            if (uri && !*uri) *uri = ogs_strdup(notif_url);
        }
    }
}

/* Whether the events of an evSubsc of a media subcomponent are those that the table allows: "only the following Enumeration "AfEvent" may be included: QOS_MONITORING, PACK_DEL_VAR, RT_DELAY_TWO_QOS_FLOWS, L4S_SUPP" (table 5.6.2.8-1, evSubsc, NOTE 1) */
static bool sub_events_allowed(const OpenAPI_events_subsc_req_data_t *subsc, uint64_t features, uint64_t features_hi, char *what, size_t what_size)
{
    OpenAPI_lnode_t *node = NULL;
    int needed = 0;

    OpenAPI_list_for_each(subsc->events, node) {
        const OpenAPI_af_event_subscription_t *event = node->data;

        if (!event) continue;
        if (event->event != OpenAPI_npcf_af_event_QOS_MONITORING && event->event != OpenAPI_npcf_af_event_PACK_DEL_VAR &&
                event->event != OpenAPI_npcf_af_event_RT_DELAY_TWO_QOS_FLOWS && event->event != OpenAPI_npcf_af_event_L4S_SUPP) {
            snprintf(what, what_size, "event %s in the evSubsc of a media subcomponent", OpenAPI_npcf_af_event_ToString(event->event));
            return false;
        }
        /* the attribute evSubsc of the media subcomponent: EnQoSMon / L4S (table 5.6.2.8-1); for QoS monitoring, EnQoSMon (clause 4.2.2.23.2) */
        needed = event->event == OpenAPI_npcf_af_event_L4S_SUPP ? 63 : 61;
        if (!((needed <= 64 ? (features >> (needed - 1)) : (features_hi >> (needed - 65))) & 1)) {
            snprintf(what, what_size, "evSubsc of a media subcomponent with %s (feature %d)", OpenAPI_npcf_af_event_ToString(event->event), needed);
            return false;
        }
    }
    return pcf_events_subscription_allowed(0, subsc, features, features_hi, what, what_size);
}

bool pcf_qos_monitoring_media_components_allowed(OpenAPI_list_t *components, bool rm, uint64_t features, uint64_t features_hi, char *what, size_t what_size)
{
    OpenAPI_lnode_t *node = NULL, *sub_node = NULL;

    OpenAPI_list_for_each(components, node) {
        OpenAPI_map_t *map = node->data;
        OpenAPI_list_t *subs;

        if (!map || !map->value) continue;
        subs = rm ? ((OpenAPI_media_component_rm_t *)map->value)->med_sub_comps : ((OpenAPI_media_component_t *)map->value)->med_sub_comps;
        OpenAPI_list_for_each(subs, sub_node) {
            OpenAPI_map_t *sub_map = sub_node->data;
            OpenAPI_events_subsc_req_data_t *subsc = NULL;
            bool ok = true;

            if (!sub_map || !sub_map->value) continue;
            if (rm) {
                OpenAPI_media_sub_component_rm_t *sub = sub_map->value;
                cJSON *json;

                if (!sub->ev_subsc) continue;
                /* the update variant has the same attributes: it is checked as the create variant that it is parsed to */
                json = OpenAPI_events_subsc_req_data_rm_convertToJSON(sub->ev_subsc);
                subsc = json ? OpenAPI_events_subsc_req_data_parseFromJSON(json) : NULL;
                if (json) cJSON_Delete(json);
                if (!subsc) {
                    snprintf(what, what_size, "evSubsc of a media subcomponent that cannot be read");
                    return false;
                }
            } else {
                OpenAPI_media_sub_component_t *sub = sub_map->value;

                if (!sub->ev_subsc) continue;
                subsc = OpenAPI_events_subsc_req_data_copy(NULL, sub->ev_subsc);
                if (!subsc) {
                    snprintf(what, what_size, "evSubsc of a media subcomponent that cannot be read");
                    return false;
                }
            }
            ok = sub_events_allowed(subsc, features, features_hi, what, what_size);
            OpenAPI_events_subsc_req_data_free(subsc);
            if (!ok) return false;
        }
    }
    return true;
}
