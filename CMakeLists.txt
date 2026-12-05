cmake_minimum_required(VERSION 3.20.0)
include(CheckCSourceCompiles)

# Manual ANT SDK install: unzip sdk-ant to <NCS>/ant.
# Force-export as cache so sysbuild/child configure also sees it.
set(_ncs_roots "")
if(DEFINED ENV{WEST_TOPDIR})
	list(APPEND _ncs_roots "$ENV{WEST_TOPDIR}")
endif()
if(DEFINED ENV{ZEPHYR_BASE})
	get_filename_component(_zephyr_parent "$ENV{ZEPHYR_BASE}" DIRECTORY)
	list(APPEND _ncs_roots "${_zephyr_parent}")
endif()

set(_ant_module_path "")
list(REMOVE_DUPLICATES _ncs_roots)
foreach(_root IN LISTS _ncs_roots)
	if(EXISTS "${_root}/ant/zephyr/module.yml")
		set(_ant_module_path "${_root}/ant")
		break()
	endif()
endforeach()

if(_ant_module_path)
	set(ZEPHYR_EXTRA_MODULES "${_ant_module_path};${ZEPHYR_EXTRA_MODULES}" CACHE STRING "Extra Zephyr modules" FORCE)
	message(STATUS "Using ANT module: ${_ant_module_path}")
else()
	message(WARNING "ANT module not found under WEST_TOPDIR/ZEPHYR_BASE parent")
endif()

find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(xds_t800_broker)

set_property(TARGET app PROPERTY C_STANDARD 11)

check_c_source_compiles("
    int main(void) {
      __auto_type x = 0;
      return 0;
    }
" HAVE_AUTO_TYPE)
check_c_source_compiles("
    int main(void) {
      int x = 0;
      __typeof__(x) y = 0;
      return y;
    }
" HAVE_TYPEOF)

if(HAVE_AUTO_TYPE)
  target_compile_definitions(app PRIVATE HAVE_AUTO_TYPE)
endif()
if(HAVE_TYPEOF)
  target_compile_definitions(app PRIVATE HAVE_TYPEOF)
endif()

execute_process(COMMAND git rev-parse --short HEAD OUTPUT_VARIABLE _git_commit ERROR_QUIET OUTPUT_STRIP_TRAILING_WHITESPACE)
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/APP_VERSION _app_version LIMIT_COUNT 1 LENGTH_MINIMUM 1 REGEX "^[0-9]+$")
target_compile_definitions(app PUBLIC "-DGIT_COMMIT=\"${_git_commit}\"" "-DAPP_VERSION_INT=${_app_version}")

zephyr_iterable_section(NAME central_profile_instance GROUP DATA_REGION ${XIP_ALIGN_WITH_INPUT})
zephyr_linker_sources(DATA_SECTIONS iterables.ld)

list(APPEND CENTRAL_SOURCES
  src/central_t800.c
)

# NORDIC SDK APP START
target_sources(app PRIVATE
  src/central_profile.c
  src/leds.c
  src/advertiser.c
  src/scanner.c
  src/gatt_callbacks.c
  src/gatt_battery.c
  src/gatt_dis.c
  src/shell_flush.c
  src/shell_bt.c
  src/bootloader.c
  src/battery_gauge.c
  src/watchdog.c
  src/poweroff.c
  src/crank_sim.c
  src/cdc_acm_serial.c
  src/nus.c
  src/main.c
  ${CENTRAL_SOURCES}
)

target_sources_ifdef(CONFIG_USE_IMU_ST_LSM6DSL app PRIVATE
  src/lsm6dsl.c
)

target_sources_ifdef(CONFIG_USE_RF_SW_CTL app PRIVATE
  src/shell_rfsw.c
)

target_sources_ifdef(CONFIG_CENTRAL_REMOTE_UGREEN app PRIVATE
  src/central_remote_ugreen.c
)

target_sources_ifdef(CONFIG_ANT app PRIVATE
  src/ant_profiles.c
  src/ant_bike_power.c
  src/ant_environ.c
  src/shell_ant_slave.c
  src/shell_ant_master.c
)

target_sources_ifdef(CONFIG_ANT_CONTROL app PRIVATE
  src/ant_control.c
)

target_sources_ifdef(CONFIG_HAS_ENVIRON_TX_TEMP app PRIVATE
  src/environ.c
)

# NORDIC SDK APP END
