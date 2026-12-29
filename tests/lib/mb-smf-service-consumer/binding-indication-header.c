/*
 * License: 5G-MAG Public License (v1.0)
 *
 * For full license terms please see the LICENSE file distributed with this
 * program. If this file is missing then the license can be retrieved from
 * https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view
 *
 * The 3gpp-Sbi-Binding header of an answer of the MB-SMF and the 3gpp-Sbi-Routing-Binding header that the consumer makes of it for the later
 * requests that target the resource: which Binding Indication of the header is the one for the resource, what the routing binding keeps of it, and
 * what the consumer holds after an answer that has one and after an answer that has none.
 * Basis: 3GPP TS 29.500 V19.7.1, clauses 5.2.3.2.5, 5.2.3.2.6, 6.12.1 and 6.12.2.
 * Baseline: TS 29.500 V19.7.1
 */
#include <stdbool.h>
#include <string.h>

#include "ogs-core.h"
#include "ogs-sbi.h"

#include "binding-indication.h"
#include "unit-test.h"

#define UT_NF_INST "54804518-4191-46b3-955c-ac631f953ed8"
#define UT_NF_SET "set1.smfset.5gc.mnc012.mcc345"
#define UT_SERVICE_SET "setxyz.snnsmf-pdusession.nfi54804518-4191-46b3-955c-ac631f953ed8.5gc.mnc012.mcc345"

/* The routing binding that the header gives; `found` is whether the header has an indication for the resource. The caller frees the string. */
static char *__routing_of(const char *header, bool *found)
{
    char *routing = NULL;

    *found = _binding_indication_routing_from(header, &routing);
    return routing;
}

/* The header gives a routing binding, and it is the one expected */
static bool __gives(const char *header, const char *expected)
{
    bool found = false;
    char *routing = __routing_of(header, &found);
    bool same = found && routing && !strcmp(routing, expected);

    if (!same) fprintf(stderr, "header \"%s\": expected routing binding \"%s\", found %d \"%s\"\n", header ? header : "(null)", expected,
                       found, routing ? routing : "(null)");
    if (routing) ogs_free(routing);
    return same;
}

/* The header has no Binding Indication for the resource */
static bool __gives_none(const char *header)
{
    bool found = true;
    char *routing = __routing_of(header, &found);
    bool none = !found && !routing;

    if (!none) fprintf(stderr, "header \"%s\": expected no Binding Indication for the resource, found %d \"%s\"\n", header ? header : "(null)",
                       found, routing ? routing : "(null)");
    if (routing) ogs_free(routing);
    return none;
}

/*
 * Case dd7eba51b822: the Binding Indication of each binding level gives the routing binding with the binding level and the binding entity IDs, in the
 * form of the examples of the Routing Binding header.
 * Basis: TS 29.500 V19.7.1 clause 5.2.3.2.5: “EXAMPLE 2: Binding to an SMF instance within SMF set of Example 1: 3gpp-Sbi-Routing-Binding: bl=nf-instance; nfinst=54804518-4191-46b3-955c-ac631f953ed8; nfset=set1.smfset.5gc.mnc012.mcc345”
 */
static bool test_dd7eba51b822_routing_binding_of_each_binding_level(unit_test_ctx *ctx)
{
    UT_BOOL_TRUE(__gives("bl=nf-set; nfset=" UT_NF_SET, "bl=nf-set; nfset=" UT_NF_SET));
    UT_BOOL_TRUE(__gives("bl=nf-instance; nfinst=" UT_NF_INST "; nfset=" UT_NF_SET, "bl=nf-instance; nfinst=" UT_NF_INST "; nfset=" UT_NF_SET));
    UT_BOOL_TRUE(__gives("bl=nfservice-set; nfserviceset=" UT_SERVICE_SET "; nfset=" UT_NF_SET,
                         "bl=nfservice-set; nfserviceset=" UT_SERVICE_SET "; nfset=" UT_NF_SET));
    UT_BOOL_TRUE(__gives("bl=nfservice-instance; nfservinst=xyz; nfserviceset=" UT_SERVICE_SET,
                         "bl=nfservice-instance; nfservinst=xyz; nfserviceset=" UT_SERVICE_SET));
    UT_BOOL_TRUE(__gives("bl=nfservice-instance; nfservinst=xyz; nfinst=" UT_NF_INST, "bl=nfservice-instance; nfservinst=xyz; nfinst=" UT_NF_INST));

    /* the header may have no space after the semicolons, and spaces around the indication */
    UT_BOOL_TRUE(__gives("  bl=nf-set;nfset=" UT_NF_SET "  ", "bl=nf-set; nfset=" UT_NF_SET));

    /* the service name and the backup NF of the routing binding header are kept */
    UT_BOOL_TRUE(__gives("bl=nf-instance; nfinst=" UT_NF_INST "; backupamfinst=54804518-4191-46b3-955c-ac631f953ed7",
                         "bl=nf-instance; nfinst=" UT_NF_INST "; backupamfinst=54804518-4191-46b3-955c-ac631f953ed7"));
    UT_BOOL_TRUE(__gives("bl=nf-set; nfset=" UT_NF_SET "; backupnf=smf-backup-1", "bl=nf-set; nfset=" UT_NF_SET "; backupnf=smf-backup-1"));
    return true;
}

/*
 * Case dd7eba51b822: what only the Binding header has (the recovery time, the notification receiver, the group and its parameters) is not in the
 * routing binding, which has the binding level and the entity IDs only.
 * Basis: TS 29.500 V19.7.1 clause 5.2.3.2.5: “Sbi-Routing-Binding-Header = "3gpp-Sbi-Routing-Binding:" OWS "bl=" blvalue 1*( ";" OWS parameter ) [";" OWS callback-uri-prefix] OWS”
 */
static bool test_dd7eba51b822_routing_binding_leaves_out_what_only_the_binding_header_has(unit_test_ctx *ctx)
{
    UT_BOOL_TRUE(__gives("bl=nf-set; nfset=" UT_NF_SET "; recoverytime= \"Tue, 04 Feb 2020 08:49:37 GMT\"; group=true; groupid=g1; "
                         "nr=http://192.0.2.1:7777/notify#c1; callback-uri-prefix",
                         "bl=nf-set; nfset=" UT_NF_SET));
    return true;
}

/*
 * Case dd7eba51b822: the header holds Binding Indications separated by commas, and a comma inside the quoted recovery time is no separator. The one for the
 * resource is the first that has no scope: those with a scope are for callbacks and for other services of the consumer.
 * Basis: TS 29.500 V19.7.1 clause 5.2.3.2.6: “This header contains a comma-delimited list of Binding Indications from an HTTP server for storage and subsequent use by an HTTP client (see clause 6.12).”
 */
static bool test_dd7eba51b822_binding_indication_for_the_resource_is_the_one_without_scope(unit_test_ctx *ctx)
{
    UT_BOOL_TRUE(__gives("bl=nf-set; nfset=" UT_NF_SET "; scope=callback, bl=nf-instance; nfinst=" UT_NF_INST "; recoverytime=\"Tue, 04 Feb 2020 08:49:37 GMT\"",
                         "bl=nf-instance; nfinst=" UT_NF_INST));
    UT_BOOL_TRUE(__gives("bl=nf-set; nfset=other.smfset.5gc.mnc012.mcc345; scope=other-service; servname=nmbsmf-mbssession, "
                         "bl=nf-set; nfset=" UT_NF_SET "; recoverytime=\"Tue, 04 Feb 2020 08:49:37 GMT\"",
                         "bl=nf-set; nfset=" UT_NF_SET));
    UT_BOOL_TRUE(__gives_none("bl=nf-set; nfset=" UT_NF_SET "; scope=callback"));
    UT_BOOL_TRUE(__gives_none("bl=nf-set; nfset=" UT_NF_SET "; scope=subscription-events, bl=nf-set; nfset=" UT_NF_SET "; scope=other-service"));
    /* a quoted string is not split, at a comma or at a semicolon: the parameter that follows the recovery time is still in its indication */
    UT_BOOL_TRUE(__gives("bl=nf-instance; recoverytime=\"Tue, 04 Feb 2020 08:49:37 GMT\"; nfinst=" UT_NF_INST, "bl=nf-instance; nfinst=" UT_NF_INST));
    UT_BOOL_TRUE(__gives("bl=nf-set; nfset=" UT_NF_SET "; recoverytime=\"Tue, 04 Feb 2020 08:49:37 GMT; scope=callback\"", "bl=nf-set; nfset=" UT_NF_SET));
    return true;
}

/*
 * Case dd7eba51b822: a Binding Indication that lacks the binding entity ID that its binding level needs is no binding for the resource.
 * Basis: TS 29.500 V19.7.1 clause 5.2.3.2.5: “nfinst (NF instance): indicates an NF Instance ID, as defined in clause 5.2.2.2.2 in TS 29.510 [8]. This parameter shall be present if the binding level is set to "nf-instance", or if the binding level is set to "nfservice-instance" and the nfserviceset parameter is not included.”
 */
static bool test_dd7eba51b822_binding_indication_without_the_entity_id_of_its_level_is_none(unit_test_ctx *ctx)
{
    UT_BOOL_TRUE(__gives_none(NULL));
    UT_BOOL_TRUE(__gives_none(""));
    UT_BOOL_TRUE(__gives_none("nfset=" UT_NF_SET));
    UT_BOOL_TRUE(__gives_none("bl=nf-set"));
    UT_BOOL_TRUE(__gives_none("bl=region; nfset=" UT_NF_SET));
    UT_BOOL_TRUE(__gives_none("bl=nf-instance; nfset=" UT_NF_SET));
    UT_BOOL_TRUE(__gives_none("bl=nf-set; nfinst=" UT_NF_INST));
    UT_BOOL_TRUE(__gives_none("bl=nfservice-set; nfset=" UT_NF_SET));
    UT_BOOL_TRUE(__gives_none("bl=nfservice-instance; nfservinst=xyz"));
    UT_BOOL_TRUE(__gives_none("bl=nfservice-instance; nfinst=" UT_NF_INST));
    /* a value that is no token */
    UT_BOOL_TRUE(__gives_none("bl=nf-set; nfset=\"" UT_NF_SET "\""));
    UT_BOOL_TRUE(__gives_none("bl=nf-set; nfset="));
    /* the first one that is usable is taken */
    UT_BOOL_TRUE(__gives("bl=nf-set, bl=nf-set; nfset=" UT_NF_SET, "bl=nf-set; nfset=" UT_NF_SET));
    return true;
}

/*
 * Case dd7eba51b822: a resource that the Binding Indication says is bound exclusively to one NF service instance has no routing binding to send, and
 * that indication is a binding for the resource (it replaces what was held). The parameter is valid with the binding level of the NF service instance only.
 * Basis: TS 29.500 V19.7.1 clause 5.2.3.2.6: “When this parameter is present, the blvalue shall be set to "nfservice-instance", the nfservinst parameter shall be present and either the nfserviceset parameter or the nfinst parameter shall be present.”
 */
static bool test_dd7eba51b822_no_redundancy_binding_has_no_routing_binding(unit_test_ctx *ctx)
{
    bool found = false;
    char *routing = __routing_of("bl=nfservice-instance; nfservinst=xyz; nfinst=" UT_NF_INST "; no-redundancy=true", &found);

    UT_BOOL_TRUE(found);
    UT_PTR_NULL(routing);
    routing = __routing_of("bl=nfservice-instance; nfservinst=xyz; nfserviceset=" UT_SERVICE_SET "; no-redundancy=true", &found);
    UT_BOOL_TRUE(found);
    UT_PTR_NULL(routing);

    UT_BOOL_TRUE(__gives_none("bl=nf-set; nfset=" UT_NF_SET "; no-redundancy=true"));
    UT_BOOL_TRUE(__gives_none("bl=nfservice-instance; nfinst=" UT_NF_INST "; no-redundancy=true"));
    return true;
}

static ogs_sbi_response_t *__response_with(const char *key, const char *value)
{
    ogs_sbi_response_t *response = ogs_sbi_response_new();

    if (key) ogs_sbi_header_set(response->http.headers, key, value);
    return response;
}

/*
 * Case dd7eba51b822: the Binding Indication of an answer is in its 3gpp-Sbi-Binding header: the parsed message has it, or the HTTP headers of the
 * response have it when only the header of the response was parsed.
 * Basis: TS 29.500 V19.7.1 clause 6.12.1: “A service response may convey a Binding Indication for a resource using a 3gpp-Sbi-Binding header.”
 */
static bool test_dd7eba51b822_binding_indication_of_an_answer(unit_test_ctx *ctx)
{
    ogs_sbi_message_t message;
    ogs_sbi_response_t *response = __response_with("3GPP-SBI-BINDING", "bl=nf-set; nfset=" UT_NF_SET);
    ogs_sbi_response_t *empty = __response_with(NULL, NULL);
    char text[] = "bl=nf-set; nfset=from.message";

    memset(&message, 0, sizeof(message));
    UT_PTR_NULL(_binding_indication_of_answer(NULL, NULL));
    UT_PTR_NULL(_binding_indication_of_answer(&message, NULL));
    UT_PTR_NULL(_binding_indication_of_answer(&message, empty));
    UT_STR_EQUAL(_binding_indication_of_answer(&message, response), "bl=nf-set; nfset=" UT_NF_SET);
    UT_STR_EQUAL(_binding_indication_of_answer(NULL, response), "bl=nf-set; nfset=" UT_NF_SET);

    message.http.custom.binding = text;
    UT_STR_EQUAL(_binding_indication_of_answer(&message, response), "bl=nf-set; nfset=from.message");
    UT_STR_EQUAL(_binding_indication_of_answer(&message, NULL), "bl=nf-set; nfset=from.message");

    ogs_sbi_response_free(response);
    ogs_sbi_response_free(empty);
    return true;
}

/*
 * Case dd7eba51b822: what the consumer holds for the resource after an answer. An answer with a Binding Indication replaces it. An answer without one
 * leaves it, because the absence means that the earlier one has not changed. The answer that creates the resource has no earlier Binding Indication that is
 * the MB-SMF's for it: what is held is dropped, and replaced by the one the answer gives.
 * Basis: TS 29.500 V19.7.1 clause 6.12.1: “Once a binding indication has been received for a particular resource or scope, the absence of a binding indication for the same resource or scope in a subsequent request/response message shall be interpreted as meaning that the earlier received binding indication for that resource or scope has not changed, unless specified otherwise in the rest of the specification (see scenarios with NF service producer or consumer change further down, and clause 6.12.4 for inter-AMF mobility scenarios).”
 */
static bool test_dd7eba51b822_binding_held_after_an_answer(unit_test_ctx *ctx)
{
    ogs_sbi_response_t *with = __response_with(OGS_SBI_CUSTOM_BINDING, "bl=nf-set; nfset=new.smfset.5gc.mnc012.mcc345; recoverytime=\"Tue, 04 Feb 2020 08:49:37 GMT\"");
    ogs_sbi_response_t *scoped = __response_with(OGS_SBI_CUSTOM_BINDING, "bl=nf-set; nfset=cb.smfset.5gc.mnc012.mcc345; scope=callback");
    ogs_sbi_response_t *exclusive = __response_with(OGS_SBI_CUSTOM_BINDING, "bl=nfservice-instance; nfservinst=xyz; nfinst=" UT_NF_INST "; no-redundancy=true");
    ogs_sbi_response_t *without = __response_with(NULL, NULL);
    char *held = ogs_strdup("bl=nf-set; nfset=" UT_NF_SET);

    /* no Binding Indication: held stays */
    _binding_indication_keep(&held, NULL, without, false);
    UT_STR_EQUAL(held, "bl=nf-set; nfset=" UT_NF_SET);
    _binding_indication_keep(&held, NULL, NULL, false);
    UT_STR_EQUAL(held, "bl=nf-set; nfset=" UT_NF_SET);
    /* one for callbacks is not for the resource */
    _binding_indication_keep(&held, NULL, scoped, false);
    UT_STR_EQUAL(held, "bl=nf-set; nfset=" UT_NF_SET);

    /* a Binding Indication: replaces */
    _binding_indication_keep(&held, NULL, with, false);
    UT_STR_EQUAL(held, "bl=nf-set; nfset=new.smfset.5gc.mnc012.mcc345");

    /* exclusive binding: nothing to send from then on */
    _binding_indication_keep(&held, NULL, exclusive, false);
    UT_PTR_NULL(held);

    /* the answer that creates the resource: the earlier one is dropped where there is no new one */
    held = ogs_strdup("bl=nf-set; nfset=" UT_NF_SET);
    _binding_indication_keep(&held, NULL, without, true);
    UT_PTR_NULL(held);
    held = ogs_strdup("bl=nf-set; nfset=" UT_NF_SET);
    _binding_indication_keep(&held, NULL, with, true);
    UT_STR_EQUAL(held, "bl=nf-set; nfset=new.smfset.5gc.mnc012.mcc345");

    ogs_free(held);
    ogs_sbi_response_free(with);
    ogs_sbi_response_free(scoped);
    ogs_sbi_response_free(exclusive);
    ogs_sbi_response_free(without);
    return true;
}

/*
 * Case dd7eba51b822: the routing binding that is held goes into the request that is built, as its Routing Binding Indication; with none held the request
 * has none.
 * Basis: TS 29.500 V19.7.1 clause 6.12.2: “The NF Service Consumer shall store the Binding Indication received from the NF Service Producer and include it in a 3gpp-Sbi-Routing-Binding header in subsequent related service requests targeting the NF Service Resource.”
 */
static bool test_dd7eba51b822_routing_binding_goes_in_the_request(unit_test_ctx *ctx)
{
    ogs_sbi_message_t message;

    memset(&message, 0, sizeof(message));
    _binding_indication_set_routing(&message, "bl=nf-set; nfset=" UT_NF_SET);
    UT_STR_EQUAL(message.http.custom.routing_binding, "bl=nf-set; nfset=" UT_NF_SET);
    _binding_indication_set_routing(&message, NULL);
    UT_PTR_NULL(message.http.custom.routing_binding);
    _binding_indication_set_routing(&message, "");
    UT_PTR_NULL(message.http.custom.routing_binding);
    return true;
}

static const unit_test_t test_dd7eba51b822_routing_binding_of_each_binding_level_desc = {
    .name = "binding-indication: case dd7eba51b822 the routing binding of each binding level",
    .fn = test_dd7eba51b822_routing_binding_of_each_binding_level
};

static const unit_test_t test_dd7eba51b822_routing_binding_leaves_out_what_only_the_binding_header_has_desc = {
    .name = "binding-indication: case dd7eba51b822 the routing binding leaves out what only the Binding header has",
    .fn = test_dd7eba51b822_routing_binding_leaves_out_what_only_the_binding_header_has
};

static const unit_test_t test_dd7eba51b822_binding_indication_for_the_resource_is_the_one_without_scope_desc = {
    .name = "binding-indication: case dd7eba51b822 the Binding Indication for the resource is the first without a scope",
    .fn = test_dd7eba51b822_binding_indication_for_the_resource_is_the_one_without_scope
};

static const unit_test_t test_dd7eba51b822_binding_indication_without_the_entity_id_of_its_level_is_none_desc = {
    .name = "binding-indication: case dd7eba51b822 a Binding Indication without the entity ID of its level is none",
    .fn = test_dd7eba51b822_binding_indication_without_the_entity_id_of_its_level_is_none
};

static const unit_test_t test_dd7eba51b822_no_redundancy_binding_has_no_routing_binding_desc = {
    .name = "binding-indication: case dd7eba51b822 a no-redundancy binding has no routing binding",
    .fn = test_dd7eba51b822_no_redundancy_binding_has_no_routing_binding
};

static const unit_test_t test_dd7eba51b822_binding_indication_of_an_answer_desc = {
    .name = "binding-indication: case dd7eba51b822 the Binding Indication of an answer is in its 3gpp-Sbi-Binding header",
    .fn = test_dd7eba51b822_binding_indication_of_an_answer
};

static const unit_test_t test_dd7eba51b822_binding_held_after_an_answer_desc = {
    .name = "binding-indication: case dd7eba51b822 what is held after an answer with a Binding Indication and after one without",
    .fn = test_dd7eba51b822_binding_held_after_an_answer
};

static const unit_test_t test_dd7eba51b822_routing_binding_goes_in_the_request_desc = {
    .name = "binding-indication: case dd7eba51b822 the routing binding held goes in the request",
    .fn = test_dd7eba51b822_routing_binding_goes_in_the_request
};

__attribute__ ((constructor))
static void _init_binding_indication_header_fn()
{
    register_unit_test(&test_dd7eba51b822_routing_binding_of_each_binding_level_desc);
    register_unit_test(&test_dd7eba51b822_routing_binding_leaves_out_what_only_the_binding_header_has_desc);
    register_unit_test(&test_dd7eba51b822_binding_indication_for_the_resource_is_the_one_without_scope_desc);
    register_unit_test(&test_dd7eba51b822_binding_indication_without_the_entity_id_of_its_level_is_none_desc);
    register_unit_test(&test_dd7eba51b822_no_redundancy_binding_has_no_routing_binding_desc);
    register_unit_test(&test_dd7eba51b822_binding_indication_of_an_answer_desc);
    register_unit_test(&test_dd7eba51b822_binding_held_after_an_answer_desc);
    register_unit_test(&test_dd7eba51b822_routing_binding_goes_in_the_request_desc);
}

/* vim:ts=8:sts=4:sw=4:expandtab:
 */
