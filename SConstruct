
#To examine commands:
#  scons --dry-run

import os
import platform
import shutil
import subprocess

USEOMP = False
USEMPI = False

libs = Split("""jsoncpp
                readline
                curl
                hdf5_hl
                hdf5
                netcdf
                pthread
                boost_system
                boost_filesystem
                boost_program_options
                boost_thread
                boost_mpi
                boost_serialization
                boost_log
                lapacke
                lapack
                gfortran""")

local_include_paths = ['./include']
                                                            
src_files = Split("""src/TEM.cpp
                     src/TEMUtilityFunctions.cpp
                     src/OutputEstimate.cpp
                     src/CalController.cpp
                     src/TEMLogger.cpp 
                     src/ArgHandler.cpp
                     src/Climate.cpp
                     src/ModelData.cpp
                     src/Runner.cpp
                     src/BgcData.cpp
                     src/CohortData.cpp
                     src/EnvData.cpp
                     src/EnvDataDly.cpp
                     src/FireData.cpp
                     src/RestartData.cpp
                     src/WildFire.cpp
                     src/DoubleLinkedList.cpp
                     src/Ground.cpp
                     src/Vegetation.cpp
                     src/MineralInfo.cpp
                     src/Moss.cpp
                     src/Organic.cpp
                     src/Snow.cpp
                     src/SoilParent.cpp
                     src/Layer.cpp
                     src/MineralLayer.cpp
                     src/MossLayer.cpp
                     src/OrganicLayer.cpp
                     src/ParentLayer.cpp
                     src/SnowLayer.cpp
                     src/SoilLayer.cpp
                     src/CohortLookup.cpp
                     src/Cohort.cpp
                     src/Integrator.cpp
                     src/Richards.cpp
                     src/Snow_Env.cpp
                     src/Soil_Bgc.cpp
                     src/Soil_Env.cpp
                     src/SoilParent_Env.cpp
                     src/Stefan.cpp
                     src/TemperatureUpdator.cpp
                     src/CrankNicholson.cpp
                     src/tbc-debug-util.cpp
                     src/Vegetation_Bgc.cpp
                     src/Vegetation_Env.cpp""")


platform_name = platform.system()
release = platform.release()
comp_name = platform.node()
uname = platform.uname()

platform_libs = []
platform_include_path = []
platform_library_path = []

# By default, attempt to find g++. Will be overwritten later if necessary.
compiler = shutil.which('g++')
print(compiler)

# Determine platform and modify libraries and paths accordingly
# This should only be general linux paths. Machine-specific paths
#   are added below.
if platform_name == 'Linux':
  homedir = os.path.expanduser('~')
  print("homedir: " + homedir)
  print(comp_name)
  platform_include_path = ['/home/UA/rarutter/downloads/hdf5-1.8.19/hdf5/include',
                           '/home/UA/rarutter/downloads/netcdf-4.4.1.1/netcdf/include',
                           '/usr/include',
                           '/usr/include/openmpi-x86_64',
                           '/usr/include/jsoncpp',
                           '/usr/include/lapacke',
                           '/home/vagrant/netcdf-4.4.1.1/netcdf/include',
                           '~/usr/local/include']

  platform_library_path = ['/u1/uaf/rarutter/custom_software/boost_1_55_0/lib', '/home/vagrant/netcdf-4.4.1.1/netcdf/lib', '/home/vagrant/hdf5-1.8.19/hdf5/lib', '/home/UA/rarutter/downloads/netcdf-4.4.1.1/netcdf/lib', '/home/UA/rarutter/downloads/hdf5-1.8.19/hdf5/lib', '/usr/lib64', '~/usr/local/lib']

  compiler_flags = '-Wno-error -ansi -g -fPIC -std=c++11 -DBOOST_ALL_DYN_LINK -DBOOST_NO_CXX11_SCOPED_ENUMS -DGNU_FPE'
  platform_libs = libs


elif platform_name == 'Darwin':
 
  # See ua-snap/dvm-dos-tem PR #300 for discussion
  if(USEOMP):
    print("%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%")
    print("NOTE: OpenMP not working on OSX! Reverting to serial build....")
    print("%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%")
    print("")
    USEOMP = False

  # On OSX, using Homebrew, alternate g++ versions are installed so as not
  # to interfere with the system g++, so here, we have to set the compiler
  # to the specific version of g++ that we need.
  compiler = shutil.which('g++-4.8')

  platform_include_path = ['/usr/local/include']
  platform_library_path = ['/usr/local/lib']

  compiler_flags = '-Werror -fpermissive -ansi -g -fPIC -std=c++11 -DBOOST_ALL_DYN_LINK -DBSD_FPE'

  # This is not really a Darwin-specific thing so much as the fact that
  # for Tobey, when he installed boost, he inadvertantly specified that
  # the multi-threaded libs be named with the -mt suffix.
  for lib in libs:
    if lib.startswith('boost'):
      platform_libs.append(lib + '-mt')
    else:
      platform_libs.append(lib)

  # statically link jsoncpp
  # apparently the shared library version of jsoncpp has some bugs.
  # See the note at the top of the SConstruct file:
  # https://github.com/jacobsa/jsoncpp/blob/master/SConstruct
  #platform_libs[:] = [lib for lib in platform_libs if not lib == 'jsoncpp']
  #platform_libs.append(File('/usr/local/lib/libjsoncpp.a'))

  # no profiler at this time
  platform_libs[:] = [lib for lib in platform_libs if not lib == 'profiler']


if comp_name == 'aeshna':
  platform_include_path.append('/home/tobey/usr/local/include')
  platform_library_path.append('/home/tobey/usr/local/lib')


if 'chinook' in comp_name:
  compiler_flags = compiler_flags.replace('c++11', 'c++0x')

  platform_libs[:] = [lib for lib in platform_libs if not lib == 'jsoncpp']
  platform_libs.append('json_linux-gcc-4.4.7_libmt')

  platform_include_path.insert(0, homedir + '/custom_software/openmpi-4.1.0/include')
  platform_include_path.insert(0, homedir + '/custom_software/jsoncpp/include')
  platform_include_path.insert(0, homedir + '/custom_software/boost_1_55_0/include')
  platform_include_path.insert(0, homedir + '/custom_software/netcdf-4.4.1.1/netcdf/include')
  platform_include_path.insert(0, homedir + '/custom_software/lapack-3.8.0/LAPACKE/include')

  platform_library_path.insert(0, homedir + '/custom_software/jsoncpp/libs/linux-gcc-4.4.7')
  platform_library_path.insert(0, homedir + '/custom_software/boost_1_55_0/lib')
  platform_library_path.insert(0, homedir + '/custom_software/hdf5-1.8.19/hdf5/lib')
  platform_library_path.insert(0, homedir + '/custom_software/netcdf-4.4.1.1/netcdf/lib')
  platform_library_path.insert(0, homedir + '/custom_software/openmpi-4.1.0/lib')
  platform_library_path.insert(0, homedir + '/custom_software/lapack-3.8.0')


if comp_name == 'atlas.snap.uaf.edu':
  platform_libs[:] = [lib for lib in platform_libs if not lib == 'jsoncpp']
  platform_libs.append('json_linux-gcc-4.4.7_libmt')

  # Note: 07-21-2017 - tbc updated the jsoncpp build, so we 
  # can use his version instead of ruth's. Ruth's older build
  # is in /home/UA/rarutter/include, and /home/UA/rarutter/lib
  platform_include_path.insert(0, '/home/UA/tcarman2/boost_1_55_0/')
  platform_include_path.insert(0, '/home/UA/tcarman2/custom-software/jsoncpp/include')

  platform_library_path.insert(0, '/home/UA/tcarman2/custom-software/jsoncpp/libs/linux-gcc-4.4.7')
  platform_library_path.insert(0, '/home/UA/tcarman2/boost_1_55_0/stage/lib')


if(USEOMP):
  #append build flag for openmp
  compiler_flags = compiler_flags + ' -fopenmp'

# Modify setup for MPI, if necessary
if(USEMPI):
  compiler = shutil.which('mpic++')
  print(compiler)

  # append src/parallel-code stuff to src_files and include_paths and libs
  #local_include_paths.append('src/parallel-code')

  compiler_flags = compiler_flags + ' -m64 -DWITHMPI'

#  libs.append(Split("""mpi_cxx
#                       mpi"""))
  libs.append("mpi")


#VariantDir('scons_obj','src', duplicate=0)

print("Compiler: " + compiler)

GIT_SHA = subprocess.check_output(
    ['git', '-c', 'safe.directory={}'.format(os.path.abspath('.')),
     'describe', '--abbrev=6', '--dirty', '--always', '--tags'],
    universal_newlines=True).strip()
compiler_flags += ' -DGIT_SHA=\\"' + GIT_SHA + '\\"'

#Object compilation
object_list = Object(src_files, CXX=compiler, CPPPATH=platform_include_path,
                     CPPFLAGS=compiler_flags)

#remove paths from the object file names - unused for now
#object_file_list = [os.path.basename(str(object)) for object in object_list]

Program('dvmdostem', object_list, CXX=compiler, CPPPATH=local_include_paths,
        LIBS=platform_libs, LIBPATH=platform_library_path, 
        LINKFLAGS="-fopenmp")

test_compiler_flags = compiler_flags.replace('c++11', 'c++14').replace('c++0x', 'c++14')
test_object_list = [
    Object('obj/TestMain.o', 'tests/cpp/TestMain.cpp', CXX=compiler,
           CPPPATH=platform_include_path + local_include_paths,
           CPPFLAGS=test_compiler_flags),
    Object('obj/CalendarTest.o', 'tests/cpp/CalendarTest.cpp', CXX=compiler,
           CPPPATH=platform_include_path + local_include_paths,
           CPPFLAGS=test_compiler_flags),
    Object('obj/SoilBgcCH4Test.o', 'tests/cpp/SoilBgcCH4Test.cpp',
           CXX=compiler, CPPPATH=platform_include_path + local_include_paths,
           CPPFLAGS=test_compiler_flags),
]
test_model = Split("""TEMUtilityFunctions TEMLogger Soil_Bgc Ground Layer SoilLayer
                      ParentLayer BgcData CohortData EnvData CohortLookup DoubleLinkedList
                      MineralInfo Moss Organic Snow SoilParent ThermokarstData MineralLayer
                      OrganicLayer MossLayer SnowLayer""")
for name in test_model:
    test_object_list.extend(Object('obj/test_' + name + '.o', 'src/' + name + '.cpp',
                                   CXX=compiler, CPPPATH=platform_include_path,
                                   CPPFLAGS=compiler_flags))
test_libs = Split("""gtest
                     netcdf
                     boost_system
                     boost_filesystem
                     boost_program_options
                     boost_thread
                     boost_log
                     jsoncpp
                     pthread
                     readline
                     lapacke""")
test_program = Program('dvmdostem-tests', test_object_list, CXX=compiler,
                       LIBS=test_libs)
Alias('test', test_program)
#Library()
