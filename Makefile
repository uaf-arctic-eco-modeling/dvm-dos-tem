# Basic dvm-dos-tem Makefile 

# Add compiler flag for enabling floating point exceptions:
# -DBSD_FPE for BSD (OSX)
# -DGNU_FPE for various Linux

CC=g++
CFLAGS=-c -ansi -g -gdwarf-2 -std=c++11 -fPIC -DBOOST_ALL_DYN_LINK -Werror # -W -Wall -Werror -Wno-system-headers
LIBS=-lnetcdf -lboost_system -lboost_filesystem \
-lboost_program_options -lboost_thread -lboost_log -ljsoncpp -lpthread -lreadline -llapacke

USEMPI = false
USEOMP = false

ifeq ($(USEMPI),true)
  MPIINCLUDES = $(shell mpic++ -showme:compile)
  MPICFLAGS = -DWITHMPI
  MPILFLAGS = $(shell mpic++ -showme:link)
else
  # do nothing..
endif

ifeq ($(USEOMP),true)
  OMPCFLAGS = -fopenmp
  OMPLFLAGS = -fopenmp
else
endif

# Create a build directory for .o object files.
# Crude because this gets run everytime the Makefile
# is parsed. But it works.
$(shell mkdir -p obj)

APPNAME=dvmdostem
TEST_APPNAME=dvmdostem-tests
LIBDIR=$(SITE_SPECIFIC_LIBS)
INCLUDES=$(SITE_SPECIFIC_INCLUDES)
SOURCES= 	src/TEM.o \
		src/TEMLogger.o \
		src/CalController.o \
		src/ArgHandler.o \
		src/TEMUtilityFunctions.o \
		src/Climate.o \
		src/OutputEstimate.o \
		src/Runner.o \
		src/BgcData.o \
		src/CohortData.o \
		src/EnvData.o \
		src/EnvDataDly.o \
		src/FireData.o \
		src/RestartData.o \
		src/WildFire.o \
		src/DoubleLinkedList.o \
		src/Ground.o \
		src/MineralInfo.o \
		src/Moss.o \
		src/Organic.o \
		src/Snow.o \
		src/SoilParent.o \
		src/Vegetation.o \
		src/CohortLookup.o \
		src/Cohort.o \
		src/Integrator.o \
		src/ModelData.o \
		src/Richards.o \
		src/Snow_Env.o \
		src/Soil_Bgc.o \
		src/Soil_Env.o \
		src/SoilParent_Env.o \
		src/Stefan.o \
		src/TemperatureUpdator.o \
		src/CrankNicholson.o \
		src/tbc-debug-util.o \
		src/Vegetation_Bgc.o \
		src/Vegetation_Env.o \
		src/Layer.o \
		src/MineralLayer.o \
		src/MossLayer.o \
		src/OrganicLayer.o \
		src/ParentLayer.o \
		src/SnowLayer.o \
		src/SoilLayer.o \
		src/Thermokarst.o \
		src/ThermokarstData.o 

OBJECTS =	ArgHandler.o \
		TEMLogger.o \
		CalController.o \
		TEMUtilityFunctions.o \
		Climate.o \
		OutputEstimate.o \
		Runner.o \
		BgcData.o \
		CohortData.o \
		EnvData.o \
		EnvDataDly.o \
		FireData.o \
		RestartData.o \
		WildFire.o \
		DoubleLinkedList.o \
		Ground.o \
		MineralInfo.o \
		Moss.o \
		Organic.o \
		Snow.o \
		SoilParent.o \
		Vegetation.o \
		CohortLookup.o \
		Cohort.o \
		Integrator.o \
		ModelData.o \
		Richards.o \
		Snow_Env.o \
		Soil_Bgc.o \
		Soil_Env.o \
		SoilParent_Env.o \
		Stefan.o \
		CrankNicholson.o \
		tbc-debug-util.o \
		Vegetation_Bgc.o \
		Vegetation_Env.o \
		Layer.o \
		MineralLayer.o \
		MossLayer.o \
		OrganicLayer.o \
		ParentLayer.o \
		SnowLayer.o \
		SoilLayer.o \
		TemperatureUpdator.o \
		Thermokarst.o \
		ThermokarstData.o


# Set if not set from environment or command line...
# CAUTION! You could override this from command line in a totally
# meaningless way. But this is useful in a container build environment where
# we might not be in a git repo and therefore can't call git describe...
GIT_SHA ?= $(shell git describe --abbrev=6 --dirty --always --tags)


TEMOBJ = obj/TEM.o
TEST_MODEL = TEMUtilityFunctions TEMLogger Soil_Bgc Ground Layer SoilLayer \
             ParentLayer BgcData CohortData EnvData CohortLookup DoubleLinkedList \
             MineralInfo Moss Organic Snow SoilParent ThermokarstData MineralLayer \
             OrganicLayer MossLayer SnowLayer
TESTOBJS = obj/TestMain.o obj/CalendarTest.o obj/SoilBgcCH4Test.o \
           $(addprefix obj/test_,$(addsuffix .o,$(TEST_MODEL)))
TEST_CFLAGS = $(filter-out -std=c++11,$(CFLAGS)) -std=c++14
TEST_INCLUDES = $(INCLUDES) -Iinclude

dvm: $(SOURCES) $(TEMOBJ)
	$(CC) $(SITE_SPECIFIC_LINK_FLAGS) -o $(APPNAME) $(INCLUDES) $(addprefix obj/, $(OBJECTS)) $(TEMOBJ) $(LIBDIR) $(LIBS) $(MPILFLAGS) $(OMPLFLAGS)

test: $(TEST_APPNAME)

$(TEST_APPNAME): $(TESTOBJS)
	$(CC) -o $(TEST_APPNAME) $(TESTOBJS) $(LIBDIR) $(LIBS) -lgtest $(MPILFLAGS) $(OMPLFLAGS)

obj/TestMain.o: tests/cpp/TestMain.cpp
	$(CC) $(TEST_CFLAGS) $(TEST_INCLUDES) $< -o $@

obj/CalendarTest.o: tests/cpp/CalendarTest.cpp include/TEMUtilityFunctions.h
	$(CC) $(TEST_CFLAGS) $(TEST_INCLUDES) $< -o $@

obj/SoilBgcCH4Test.o: tests/cpp/SoilBgcCH4Test.cpp include/Soil_Bgc.h
	$(CC) $(TEST_CFLAGS) $(TEST_INCLUDES) $< -o $@

obj/test_%.o: src/%.cpp $(wildcard include/*.h)
	$(CC) $(CFLAGS) $(MPICFLAGS) $(OMPCFLAGS) $(INCLUDES) $(MPIINCLUDES) $< -o $@

lib: $(SOURCES) 
	$(CC) -o libTEM.so -shared $(INCLUDES) $(addprefix obj/, $(OBJECTS)) $(LIBDIR) $(LIBS) $(MPILFLAGS) $(OMPLFLAGS)

CFLAGS += -DGIT_SHA=\"$(GIT_SHA)\"

.cpp.o:
	$(CC) $(CFLAGS) $(MPICFLAGS) $(OMPCFLAGS) $(INCLUDES) $(MPIINCLUDES) $< -o obj/$(notdir $@)

clean:
	rm -f $(OBJECTS) $(APPNAME) $(TEST_APPNAME) TEM.o libTEM.so* *~ obj/*
