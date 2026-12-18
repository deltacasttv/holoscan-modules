# SPDX-FileCopyrightText: Copyright (c) 2022-2026, DELTACAST.TV. All rights reserved.
# SPDX-License-Identifier: Apache-2.0
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

include(FetchContent)

# Adds the operator directory itself to CMAKE_MODULE_PATH so that a
# FindVideoMasterHD.cmake placed alongside this file is discoverable.
list(APPEND CMAKE_MODULE_PATH ${CMAKE_CURRENT_LIST_DIR})

FetchContent_Declare(
    VideoMasterAPIHelper
    GIT_REPOSITORY  https://github.com/deltacasttv/videomaster-api-helper.git
    GIT_TAG         1.3.0
)
FetchContent_MakeAvailable(VideoMasterAPIHelper)

find_package(VideoMasterHD REQUIRED)

# VHD_CORE_BOARD_CAP_RDMA_COMPATIBLE (nv-p2p board capability) exists since VideoMaster SDK 6.35.
if(VideoMasterHD_VERSION VERSION_GREATER_EQUAL 6.35)
  set(HOLOSCAN_VIDEOMASTER_HAS_RDMA_CAP TRUE)
else()
  set(HOLOSCAN_VIDEOMASTER_HAS_RDMA_CAP FALSE)
endif()

# GPUDirect RDMA through Linux dma-buf needs VideoMaster SDK 6.39 or later.
if(VideoMasterHD_VERSION VERSION_GREATER_EQUAL 6.39)
  set(HOLOSCAN_VIDEOMASTER_HAS_DMABUF TRUE)
  message(STATUS "VideoMasterHD ${VideoMasterHD_VERSION}: dma-buf RDMA enabled")
else()
  set(HOLOSCAN_VIDEOMASTER_HAS_DMABUF FALSE)
  message(STATUS "VideoMasterHD ${VideoMasterHD_VERSION}: dma-buf RDMA disabled (needs 6.39+)")
endif()

add_library(videomaster SHARED
  videomaster_base.hpp
  videomaster_base.cpp
  videomaster_rdma.hpp
  videomaster_rdma.cpp
  videomaster_source.hpp
  videomaster_source.cpp
  videomaster_transmitter.hpp
  videomaster_transmitter.cpp
)
add_library(holoscan::videomaster ALIAS videomaster)

target_include_directories(videomaster INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
# Propagate the compile guard so consumers (#ifdef DELTACAST_VIDEOMASTER in main.cpp)
# pick it up automatically when they link this target.
target_compile_definitions(videomaster INTERFACE DELTACAST_VIDEOMASTER)
if(HOLOSCAN_VIDEOMASTER_HAS_RDMA_CAP)
  target_compile_definitions(videomaster PRIVATE HOLOSCAN_VIDEOMASTER_HAS_RDMA_CAP=1)
endif()
if(HOLOSCAN_VIDEOMASTER_HAS_DMABUF)
  target_compile_definitions(videomaster PRIVATE HOLOSCAN_VIDEOMASTER_HAS_DMABUF=1)
endif()
target_link_libraries(videomaster
  PUBLIC
    VideoMasterAPIHelper
    VideoMasterHD::Core
    CUDA::cudart
    CUDA::cuda_driver
    GXF::multimedia
    GXF::std
    holoscan::core
)

add_subdirectory(python)
