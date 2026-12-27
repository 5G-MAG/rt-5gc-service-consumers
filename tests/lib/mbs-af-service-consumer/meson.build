# License: 5G-MAG Public License (v1.0)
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

mbs_af_test_harness_src = files('''
    main.c
    unit-test.c
    unit-test.h
'''.split())

mbs_af_builders_src = files('''
    lib-mbs-af-service-consumer.c
    lib-mbs-af-sc-core.c
    lib-nbsf-management.c
    lib-nef-iptvconfiguration.c
    lib-nmbsf-mbsuserservice.c
    lib-nmbsf-mbsuserdataingest.c
    lib-nnef-mbsgroupmsg.c
    lib-nnef-mbssession.c
    lib-nnef-mbsuserdataingest.c
    lib-nnef-mbsuserservice.c
    lib-nnef-mbstmgi.c
    lib-npcf-mbspolicyauth.c
'''.split())
mbs_af_builders_lib = static_library('mbsafbuild', mbs_af_builders_src,
                                     link_with: libcore,
                                     dependencies: [ libsbi_dep, libproto_dep, libsbi_openapi_dep, pcre2_dep ],
                                     include_directories: [ libcore_inc, libscmbsaf_inc, libinc ])

mbs_af_test_harness_exe = executable('mbs-af-sc-unit-tests', mbs_af_test_harness_src,
                                     link_whole: [mbs_af_builders_lib],
                                     link_with: libcore,
                                     dependencies: [ libsbi_dep, libproto_dep, libsbi_openapi_dep, pcre2_dep ],
                                     include_directories: [ libcore_inc, libscmbsaf_inc, libinc ])
test('mbs-af-sc-unit-tests', mbs_af_test_harness_exe, suite: 'unit', args: ['-c'] + files('unit-test.yaml'))
