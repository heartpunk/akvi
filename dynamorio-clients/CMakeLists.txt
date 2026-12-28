cmake_minimum_required(VERSION 3.14)

project(memval_complete)

# Find DynamoRIO
find_package(DynamoRIO 11.0 REQUIRED)
if (NOT DynamoRIO_FOUND)
  message(FATAL_ERROR "DynamoRIO package required to build")
endif()

# Configure DynamoRIO
configure_DynamoRIO_global(OFF ON)

# Build memval_complete - memory operations with values
add_library(memval_complete SHARED memval_complete.c)
configure_DynamoRIO_client(memval_complete)
use_DynamoRIO_extension(memval_complete drmgr)
use_DynamoRIO_extension(memval_complete drreg)
use_DynamoRIO_extension(memval_complete drutil)
use_DynamoRIO_extension(memval_complete drx)

DynamoRIO_get_full_path(client_path1 memval_complete "")
add_custom_command(TARGET memval_complete
  POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E echo "Usage: drrun -c ${client_path1} -- <program>"
  VERBATIM)

foreach(client exhaustive_trace exhaustive_window)
  add_library(${client} SHARED ${client}.c)
  configure_DynamoRIO_client(${client})
  use_DynamoRIO_extension(${client} drmgr)
  use_DynamoRIO_extension(${client} drreg)
  use_DynamoRIO_extension(${client} drutil)
  use_DynamoRIO_extension(${client} drx)
endforeach()
