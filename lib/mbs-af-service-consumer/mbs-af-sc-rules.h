#ifndef MBS_AF_SC_RULES_H
#define MBS_AF_SC_RULES_H
/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * What the specifications require of an AF beyond the data types of their OpenAPI files: attributes that are only
 * allowed under a condition, the features that a request has to announce, what a response has to contain because of
 * what the request asked.
 */

#include <stdbool.h>

#include "mbs-af-service-consumer.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Library Internals */
bool _mbs_af_sc_rules_check_request(const mbs_af_sc_op_t *op, const cJSON *body, char *err, size_t err_len);
bool _mbs_af_sc_rules_check_notification(const mbs_af_sc_callback_t *cb, const cJSON *body, char *err, size_t err_len);
void _mbs_af_sc_rules_check_response(const mbs_af_sc_op_t *op, const cJSON *request_body, mbs_af_sc_result_t *result);

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

#endif /* MBS_AF_SC_RULES_H */
