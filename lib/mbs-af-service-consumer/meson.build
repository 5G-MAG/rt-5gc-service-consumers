# License: 5G-MAG Public License (v1.0)
#
# For full license terms please see the LICENSE file distributed with this
# program. If this file is missing then the license can be retrieved from
# https://drive.google.com/file/d/1cinCiA778IErENZ3JN52VFW-1ffHpx7Z/view

libapp_dep = open5gs_project.get_variable('libapp_dep')
libcore_dep = open5gs_project.get_variable('libcore_dep')
libsbi_dep = open5gs_project.get_variable('libsbi_dep')
libinc = open5gs_project.get_variable('libinc')

libscmbsaf_version_major = 1
libscmbsaf_version_minor = 0
libscmbsaf_version_micro = 0

libscmbsaf_version = '@0@.@1@.@2@'.format(libscmbsaf_version_major,libscmbsaf_version_minor,libscmbsaf_version_micro)
libscmbsaf_title = 'MBS AF service consumer library'
libscmbsaf_description = 'Library that provides a C language API for the requests, responses and notifications that an Application Function exchanges with the NEF (TS 29.522 Nnef_MBS APIs) and with the PCF (TS 29.537 Npcf_MBSPolicyAuthorization).'

libscmbsaf_sources = files('''
    mbs-af-sc-schema.c
    mbs-af-sc-schema.h
    mbs-af-sc-generated.c
    mbs-af-sc-generated.h
    mbs-af-sc-rules.c
    mbs-af-sc-rules.h
    mbs-af-service-consumer.c
    mbs-af-service-consumer.h
'''.split())

libscmbsaf_public_hdrs = files('''
    mbs-af-sc-schema.h
    mbs-af-sc-generated.h
    mbs-af-service-consumer.h
'''.split())

libscmbsaf_inc = include_directories('.')

libscmbsaf = library('scmbsaf',
    sources : libscmbsaf_sources,
    c_args : '-DBUILD_MBS_AF_SC_LIB',
    include_directories : [libscmbsaf_inc, libinc],
    gnu_symbol_visibility : 'hidden',
    dependencies : [libapp_dep,
                    libcore_dep,
                    libsbi_dep],
    version : libscmbsaf_version,
    soversion : libscmbsaf_version_major.to_string(),
    install : true)

libscmbsaf_dep = declare_dependency(
    link_with : libscmbsaf,
    include_directories : [libscmbsaf_inc, libinc],
    dependencies : [libapp_dep,
                    libcore_dep,
                    libsbi_dep]
    )

