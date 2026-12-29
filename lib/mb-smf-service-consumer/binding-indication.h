#ifndef MB_SMF_CLIENT_BINDING_INDICATION_H
#define MB_SMF_CLIENT_BINDING_INDICATION_H
/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The Binding Indication that the MB-SMF gives in the 3gpp-Sbi-Binding header of a response for a resource it owns: the library keeps it
 * with the resource (the MBS Session, its status subscription, an allocated TMGI, the subscription of an MBS session context) and sends it
 * back as the 3gpp-Sbi-Routing-Binding header of the later requests that target that resource.
 */
#include <stdbool.h>

#include "ogs-sbi.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The value of the 3gpp-Sbi-Routing-Binding header that the Binding Indications of a 3gpp-Sbi-Binding header give for the resource.
 *
 * The header holds one binding indication or more, separated by commas. The one for the resource is the first that has no "scope" parameter (those
 * that have it are for callbacks and for other services of the consumer) and that has the parameters its binding level needs. The binding level and
 * the parameters that the 3gpp-Sbi-Routing-Binding header has (nfinst, nfset, nfservinst, nfserviceset, servname, backupamfinst, backupnf) are
 * copied in the order they come; the parameters that only the 3gpp-Sbi-Binding header has (the recovery time, the notification receiver, the
 * group and its parameters) are left out. A resource that the indication says is bound exclusively to one NF service instance (no-redundancy) has no
 * routing binding to send.
 *
 * @param binding_header The value of the 3gpp-Sbi-Binding header, may be `NULL`.
 * @param[out] routing The routing binding in a string that the caller frees with ogs_free(), `NULL` when the indication is a no-redundancy one or when
 *             there is none.
 * @return `true` when the header holds a Binding Indication for the resource (what the consumer held for it is replaced by it), `false` otherwise.
 */
bool _binding_indication_routing_from(const char *binding_header, char **routing);

/** The value of the 3gpp-Sbi-Binding header of an answer: the one that the parsed @p message has, or else the one in the headers of @p response; `NULL`
 * when the answer has none. Either may be `NULL`. */
const char *_binding_indication_of_answer(const ogs_sbi_message_t *message, const ogs_sbi_response_t *response);

/** Keep, in @p held, the routing binding that the answer of the MB-SMF gives for the resource.
 *
 * An answer that has no usable Binding Indication leaves what is held as it is, because the absence of a Binding Indication means that the earlier one
 * has not changed; where the answer created the resource (@p created) there is no earlier one that is the MB-SMF's for it, and what is held is dropped.
 *
 * Basis: 3GPP TS 29.500 V19.7.1, clauses 6.12.1 and 6.12.2.
 *
 * @param held The routing binding held for the resource (a string from ogs_malloc() or `NULL`), replaced.
 * @param message The parsed answer, may be `NULL`.
 * @param response The answer, may be `NULL`.
 * @param created `true` when the answer is the one that created the resource.
 */
void _binding_indication_keep(char **held, const ogs_sbi_message_t *message, const ogs_sbi_response_t *response, bool created);

/** Put the routing binding held for the resource in the request that is built from @p message (`NULL` for none). The string is not copied, the request is
 * built from it before it is freed. */
void _binding_indication_set_routing(ogs_sbi_message_t *message, const char *held);

#ifdef __cplusplus
}
#endif

/* vim:ts=8:sts=4:sw=4:expandtab:
 */

#endif /* MB_SMF_CLIENT_BINDING_INDICATION_H */
