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
    /* "It may be omitted when the QoS monitoring parameter is Packet Delay, otherwise it shall be provided when the EnQoSMon feature is supported" */
    if (p->type == PCF_QOS_MONITORING_DATA_RATE) e->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_DATA_RATE;
    else if (p->type == PCF_QOS_MONITORING_CONGESTION) e->qos_mon_param_type = OpenAPI_qos_monitoring_param_type_CONGESTION;
    if (method == OpenAPI_af_notif_method_EVENT_DETECTION && p->wait_time >= 0) { e->is_wait_time = true; e->wait_time = p->wait_time; }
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
