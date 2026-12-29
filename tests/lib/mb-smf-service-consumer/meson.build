# License: 5G-MAG Public License (v1.0)
# Copyright: (C) 2025 British Broadcasting Corporation
# Author(s): David Waring <david.waring2@bbc.co.uk>
#
# For full license terms please see the LICENSE file distributed with this
# program. If this file is missing then the license can be retrieved from
# https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view

libcore = open5gs_project.get_variable('libcore')
libcore_inc = open5gs_project.get_variable('libcore_inc')
libsbi_dep = open5gs_project.get_variable('libsbi_dep')
libproto_dep = open5gs_project.get_variable('libproto_dep')
libsbi_openapi_dep = open5gs_project.get_variable('libsbi_openapi_dep')

pcre2_dep = dependency('libpcre2-8', required: true)

mb_smf_test_harness_src = files('''
    main.c
    unit-test.c
    unit-test.h
'''.split())

mb_smf_test_libs = []

nmbsmf_builders_src = files('''
    nmbsmf-builders.c
    nmbsmf-parsers.c
    ncgi-tai-cells.c
    geographic-area-shapes.c
    intended-service-areas.c
    ext-service-area-patches.c
    binding-indication-header.c

    lib-arp.c
    lib-associated-session-id.c
    lib-binding-indication.c
    lib-civic-address.c
    lib-ext-mbs-service-area.c
    lib-flow-description.c
    lib-geographic-area.c
    lib-geographic-coordinate.c
    lib-json-patch.c
    lib-mbs-fsa-id.c
    lib-mbs-media-comp.c
    lib-mbs-media-info.c
    lib-mbs-qos-req.c
    lib-mbs-security-context.c
    lib-mbs-service-area.c
    lib-mbs-service-info.c
    lib-ncgi.c
    lib-ncgi-tai.c
    lib-nmbsmf-mbs-session-build.c
    lib-nmbsmf-mbs-session-handle.c
    lib-nmbsmf-tmgi-build.c
    lib-nmbsmf-tmgi-handle.c
    lib-ssm-addr.c
    lib-tai.c
    lib-tmgi.c
    lib-utils.c
    ogs-openapi-model-status_subscribe_req_data.c
    real-mbs-area-select.c
'''.split())
nmbsmf_builders_lib = static_library('mbsmfbuild', nmbsmf_builders_src,
                                     link_with: libcore,
                                     dependencies: [ libsbi_dep, libproto_dep, libsbi_openapi_dep, pcre2_dep ],
                                     include_directories: [ libcore_inc, libscmbsmf_inc, libinc ])
mb_smf_test_libs += [nmbsmf_builders_lib]

mb_smf_test_harness_exe = executable('mb-smf-sc-unit-tests', mb_smf_test_harness_src,
                                     link_whole: mb_smf_test_libs,
                                     link_with: libcore,
                                     dependencies: [ libsbi_dep, libproto_dep, libsbi_openapi_dep, pcre2_dep ],
                                     include_directories: [ libcore_inc, libscmbsmf_inc, libinc ])
test('mb-smf-sc-unit-tests', mb_smf_test_harness_exe, suite: 'unit', args: ['-c'] + files('unit-test.yaml'))

# The same library sources as they are (not copies), for the tests that need the MBS Session itself, its response
# handlers and the requests that it sends: the sending is intercepted in real-session-seams.c.
mb_smf_session_src = files('''
    lib-arp.c
    lib-associated-session-id.c
    lib-civic-address.c
    lib-ext-mbs-service-area.c
    lib-flow-description.c
    lib-geographic-area.c
    lib-geographic-coordinate.c
    lib-mbs-fsa-id.c
    lib-mbs-media-comp.c
    lib-mbs-media-info.c
    lib-mbs-security-context.c
    lib-mbs-service-area.c
    lib-mbs-service-info.c
    lib-ncgi.c
    lib-ncgi-tai.c
    lib-ssm-addr.c
    lib-tai.c
    lib-tmgi.c
    lib-utils.c
    ogs-openapi-model-status_subscribe_req_data.c

    real-binding-indication.c
    real-json-patch.c
    real-mbs-context.c
    real-mbs-area-select.c
    real-mbs-qos-req.c
    real-mbs-session.c
    real-nmbsmf-mbs-context-build.c
    real-nmbsmf-mbs-context-handle.c
    real-nmbsmf-mbs-session-build.c
    real-nmbsmf-mbs-session-handle.c
    real-nmbsmf-tmgi-build.c
    real-nmbsmf-tmgi-handle.c
    real-session-seams.c

    session-nmbsmf.c
    session-nmbsmf-content-type.c
    session-nmbsmf-subscribe-response.c
    session-security-context.c
    session-status-subscription.c
    context-nmbsmf.c
    session-area-policy.c
    session-contact-pcf-ind.c
    session-area-select.c
    session-request-attributes.c
    session-binding-indication.c
    session-location-dependent-parts.c
    session-subscription-patch-binding.c
'''.split())
mb_smf_session_lib = static_library('mbsmfsession', mb_smf_session_src,
                                    c_args: [ '-DUT_OPENAPI_VALIDATOR="' + meson.current_source_dir() / 'openapi_validate.py' + '"' ],
                                    link_with: libcore,
                                    dependencies: [ libsbi_dep, libproto_dep, libsbi_openapi_dep, pcre2_dep ],
                                    include_directories: [ libcore_inc, libscmbsmf_inc, libinc ])
mb_smf_session_exe = executable('mb-smf-sc-session-tests', mb_smf_test_harness_src,
                                link_whole: [mb_smf_session_lib],
                                link_with: libcore,
                                dependencies: [ libsbi_dep, libproto_dep, libsbi_openapi_dep, pcre2_dep ],
                                include_directories: [ libcore_inc, libscmbsmf_inc, libinc ])
# Each request that the tests build is checked against the pinned OpenAPI file by an external python3 process, which loads the whole
# YAML file: the default 30 seconds of meson are not enough for the whole suite on a loaded machine.
test('mb-smf-sc-session-tests', mb_smf_session_exe, suite: 'unit', args: ['-c'] + files('unit-test.yaml'), timeout: 300)
