/*
 * SPDX-FileCopyrightText: Copyright (c) 2022-2026, DELTACAST.TV. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#include "videomaster_base.hpp"

#include <cuda.h>
#include <cuda_runtime.h>

#include <cstdlib>
#include <stdexcept>
#include <string>
#include <utility>

#include "VideoMasterAPIHelper/VideoInformation/dv.hpp"
#include "VideoMasterAPIHelper/VideoInformation/sdi.hpp"
#include "VideoMasterAPIHelper/api.hpp"
#include "VideoMasterAPIHelper/api_success.hpp"
#include "VideoMasterAPIHelper/enum_to_string.hpp"
#include "VideoMasterHD_ApplicationBuffers.h"
#include "VideoMasterHD_String.h"
#include "gxf/multimedia/video.hpp"
#include "holoscan/core/gxf/gxf_utils.hpp"

namespace {

void sleep_ms(uint32_t value) { std::this_thread::sleep_for(std::chrono::milliseconds(value)); }

#if defined(HOLOSCAN_VIDEOMASTER_HAS_DMABUF) && CUDA_VERSION >= 11070
#define HOLOSCAN_VIDEOMASTER_DMABUF_RDMA 1
#endif
#if defined(HOLOSCAN_VIDEOMASTER_DMABUF_RDMA) && CUDA_VERSION >= 13000
#define HOLOSCAN_VIDEOMASTER_HOST_DMABUF_RDMA 1
#endif

// nv-p2p needs 64 KB; this also covers the page alignment required by the dma-buf export.
constexpr size_t RDMA_BUFFER_ALIGNMENT = 64 * 1024;

size_t align_up(size_t size, size_t alignment) {
  return (size + alignment - 1) / alignment * alignment;
}

std::string yes_no(std::optional<bool> value) {
  if (!value) return "unknown";
  return *value ? "yes" : "no";
}

std::string cuda_driver_error_string(CUresult result) {
  const char *message = nullptr;
  cuGetErrorString(result, &message);
  return message ? message : "unknown CUDA error";
}

std::string cuda_visible_devices() {
  const char *visible_devices = std::getenv("CUDA_VISIBLE_DEVICES");
  return visible_devices ? visible_devices : "<unset>";
}

}  // namespace

namespace holoscan::ops {

const std::unordered_map<uint32_t, VHD_STREAMTYPE> id_to_rx_stream_type = {
    {0, VHD_ST_RX0}, {1, VHD_ST_RX1}, {2, VHD_ST_RX2},   {3, VHD_ST_RX3},
    {4, VHD_ST_RX4}, {5, VHD_ST_RX5}, {6, VHD_ST_RX6},   {7, VHD_ST_RX7},
    {8, VHD_ST_RX8}, {9, VHD_ST_RX9}, {10, VHD_ST_RX10}, {11, VHD_ST_RX11},
};
const std::unordered_map<uint32_t, VHD_CORE_BOARDPROPERTY> id_to_rx_channel_type_prop = {
    {0, VHD_CORE_BP_RX0_TYPE}, {1, VHD_CORE_BP_RX1_TYPE},   {2, VHD_CORE_BP_RX2_TYPE},
    {3, VHD_CORE_BP_RX3_TYPE}, {4, VHD_CORE_BP_RX4_TYPE},   {5, VHD_CORE_BP_RX5_TYPE},
    {6, VHD_CORE_BP_RX6_TYPE}, {7, VHD_CORE_BP_RX7_TYPE},   {8, VHD_CORE_BP_RX8_TYPE},
    {9, VHD_CORE_BP_RX9_TYPE}, {10, VHD_CORE_BP_RX10_TYPE}, {11, VHD_CORE_BP_RX11_TYPE},
};
const std::unordered_map<uint32_t, VHD_STREAMTYPE> id_to_tx_stream_type = {
    {0, VHD_ST_TX0}, {1, VHD_ST_TX1}, {2, VHD_ST_TX2},   {3, VHD_ST_TX3},
    {4, VHD_ST_TX4}, {5, VHD_ST_TX5}, {6, VHD_ST_TX6},   {7, VHD_ST_TX7},
    {8, VHD_ST_TX8}, {9, VHD_ST_TX9}, {10, VHD_ST_TX10}, {11, VHD_ST_TX11},
};
const std::unordered_map<uint32_t, VHD_CORE_BOARDPROPERTY> id_to_tx_channel_type_prop = {
    {0, VHD_CORE_BP_TX0_TYPE}, {1, VHD_CORE_BP_TX1_TYPE},   {2, VHD_CORE_BP_TX2_TYPE},
    {3, VHD_CORE_BP_TX3_TYPE}, {4, VHD_CORE_BP_TX4_TYPE},   {5, VHD_CORE_BP_TX5_TYPE},
    {6, VHD_CORE_BP_TX6_TYPE}, {7, VHD_CORE_BP_TX7_TYPE},   {8, VHD_CORE_BP_TX8_TYPE},
    {9, VHD_CORE_BP_TX9_TYPE}, {10, VHD_CORE_BP_TX10_TYPE}, {11, VHD_CORE_BP_TX11_TYPE},
};
const std::unordered_map<uint32_t, VHD_CORE_BOARDPROPERTY> id_to_passive_loopback_prop = {
    {0, VHD_CORE_BP_BYPASS_RELAY_0},
    {1, VHD_CORE_BP_BYPASS_RELAY_1},
    {2, VHD_CORE_BP_BYPASS_RELAY_2},
    {3, VHD_CORE_BP_BYPASS_RELAY_3}};
const std::unordered_map<uint32_t, VHD_CORE_BOARDPROPERTY> id_to_active_loopback_prop = {
    {0, VHD_CORE_BP_ACTIVE_LOOPBACK_0}};
const std::unordered_map<uint32_t, VHD_CORE_BOARDPROPERTY> id_to_firmware_loopback_prop = {
    {0, VHD_CORE_BP_FIRMWARE_LOOPBACK_0}, {1, VHD_CORE_BP_FIRMWARE_LOOPBACK_1}};

VideoMasterBase::VideoMasterBase(bool is_input, uint32_t board_index, uint32_t channel_index,
                                 bool use_rdma, int32_t dev_id, RdmaType rdma_type)
    : _is_input(is_input),
      _board_index(board_index),
      _channel_index(channel_index),
      _use_rdma(use_rdma),
      _dev_id(dev_id),
      _rdma_type(rdma_type) {
  init_cuda_device();
}

VideoMasterBase::~VideoMasterBase() {
  _stream_handle.reset();
  free_buffers();
}

void VideoMasterBase::init_cuda_device() {
  int device_count = 0;
  cudaError_t cuda_error = cudaGetDeviceCount(&device_count);
  if (cuda_error != cudaSuccess) {
    HOLOSCAN_LOG_ERROR("Failed to get the CUDA device count: {}", cudaGetErrorString(cuda_error));
    return;
  }
  if (_dev_id < 0 || _dev_id >= device_count) {
    throw std::invalid_argument(
        fmt::format("Invalid CUDA device {}: {} CUDA device(s) visible (CUDA_VISIBLE_DEVICES={})",
                    _dev_id, device_count, cuda_visible_devices()));
  }
  // Initialize CUDA context and check for errors
  if (!set_cuda_device()) {
    _is_igpu = false;  // Default to discrete GPU behavior
    return;
  }

  cudaDeviceProp prop;
  cuda_error = cudaGetDeviceProperties(&prop, _dev_id);
  if (cuda_error != cudaSuccess) {
    HOLOSCAN_LOG_ERROR("Failed to get CUDA device properties: {}", cudaGetErrorString(cuda_error));
    _is_igpu = false;  // Default to discrete GPU behavior
    return;
  }

  _is_igpu = prop.integrated;

  char pci_bus_id[32] = {};
  cudaDeviceGetPCIBusId(pci_bus_id, sizeof(pci_bus_id), _dev_id);
  HOLOSCAN_LOG_INFO(
      "CUDA device {} initialized: {} (PCI {}, integrated: {}, {} device(s) visible, "
      "CUDA_VISIBLE_DEVICES={})",
      _dev_id, prop.name, pci_bus_id, _is_igpu, device_count, cuda_visible_devices());
  log_cuda_rdma_support();
}

void VideoMasterBase::log_cuda_rdma_support() const {
  std::string dma_buf = "n/a (CUDA < 11.7)";
  std::string host_dma_buf = "n/a (CUDA < 13)";
#if CUDA_VERSION >= 11070
  dma_buf = yes_no(cuda_device_attribute(CU_DEVICE_ATTRIBUTE_DMA_BUF_SUPPORTED));
#endif
#if CUDA_VERSION >= 13000
  host_dma_buf = yes_no(cuda_device_attribute(CU_DEVICE_ATTRIBUTE_HOST_ALLOC_DMA_BUF_SUPPORTED));
#endif
  HOLOSCAN_LOG_INFO(
      "CUDA device {} RDMA support - nv-p2p: {}, dma-buf device memory: {}, dma-buf host memory: "
      "{}",
      _dev_id, yes_no(cuda_device_attribute(CU_DEVICE_ATTRIBUTE_GPU_DIRECT_RDMA_SUPPORTED)),
      dma_buf, host_dma_buf);
}

std::optional<bool> VideoMasterBase::cuda_device_attribute(CUdevice_attribute attribute) const {
  CUdevice device = 0;
  int value = 0;
  if (cuDeviceGet(&device, _dev_id) != CUDA_SUCCESS ||
      cuDeviceGetAttribute(&value, attribute, device) != CUDA_SUCCESS) {
    return std::nullopt;
  }
  return value != 0;
}

bool VideoMasterBase::set_cuda_device() {
  cudaError_t cuda_error = cudaSetDevice(_dev_id);
  if (cuda_error != cudaSuccess) {
    HOLOSCAN_LOG_ERROR("Failed to set CUDA device {}: {}", _dev_id, cudaGetErrorString(cuda_error));
    return false;
  }
  return true;
}

void VideoMasterBase::stop_stream() {
  HOLOSCAN_LOG_INFO("Stopping stream and closing handles");

  if (_stream_handle) {
    _stream_handle.reset();
  }

  sleep_ms(200);
  set_loopback_state(true);
  sleep_ms(200);

  if (_board_handle) {
    _board_handle.reset();
  }

  free_buffers();
  HOLOSCAN_LOG_INFO("VideoMaster stream stopped and cleaned up");
}

bool VideoMasterBase::configure_board() {
  std::string api_version = Deltacast::Helper::get_api_version();
  if (api_version.empty()) {
    HOLOSCAN_LOG_ERROR("Could not retrieve VideoMaster API version");
    return false;
  }

  uint32_t nb_boards = Deltacast::Helper::get_number_of_devices();

  if (nb_boards == 0) {
    HOLOSCAN_LOG_ERROR("No deltacast boards found");
    return false;
  }

  HOLOSCAN_LOG_INFO("VideoMaster API version: {} - {} boards detected", api_version, nb_boards);

  _board_handle = std::move(Deltacast::Helper::get_board_handle(_board_index));
  if (!_board_handle) return false;

  log_board_rdma_capabilities();
  return true;
}

void VideoMasterBase::log_board_rdma_capabilities() {
#ifdef HOLOSCAN_VIDEOMASTER_HAS_RDMA_CAP
  const std::string nv_p2p = yes_no(board_capability(VHD_CORE_BOARD_CAP_RDMA_COMPATIBLE));
#else
  const std::string nv_p2p = "unknown (VideoMaster SDK < 6.35)";
#endif
#ifdef HOLOSCAN_VIDEOMASTER_HAS_DMABUF
  const std::string dma_buf = yes_no(board_capability(VHD_CORE_BOARD_CAP_DMABUF_COMPATIBLE));
#else
  const std::string dma_buf = "no (operator built with VideoMaster SDK < 6.39)";
#endif
  HOLOSCAN_LOG_INFO("Board {} RDMA support - nv-p2p: {}, dma-buf: {}", _board_index, nv_p2p,
                    dma_buf);
}

std::optional<bool> VideoMasterBase::board_capability(ULONG capability) {
  ULONG value = FALSE;
  if (VHD_GetBoardCapability(*board_handle(), capability, &value) != VHDERR_NOERROR) {
    return std::nullopt;
  }
  return value != FALSE;
}

void VideoMasterBase::select_rdma_path() {
  if (!_use_rdma) return;
  RdmaSelection selection = holoscan::ops::select_rdma_path(_rdma_type, query_rdma_support());
  if (selection.path == RdmaPath::kNone) {
    throw std::runtime_error(fmt::format("RDMA requested but unavailable on CUDA device {}: {}",
                                         _dev_id, selection.unavailable_reason));
  }
  _rdma_path = selection.path;
  HOLOSCAN_LOG_INFO("RDMA through {} selected", rdma_path_name(_rdma_path));
}

RdmaSupport VideoMasterBase::query_rdma_support() {
  RdmaSupport support;
  support.integrated_gpu = _is_igpu;
#ifdef HOLOSCAN_VIDEOMASTER_HAS_RDMA_CAP
  support.board_nvidia_p2p = board_capability(VHD_CORE_BOARD_CAP_RDMA_COMPATIBLE);
#endif
#ifdef HOLOSCAN_VIDEOMASTER_DMABUF_RDMA
  support.dma_buf_built = true;
  support.board_dma_buf = board_capability(VHD_CORE_BOARD_CAP_DMABUF_COMPATIBLE).value_or(false);
  support.device_dma_buf =
      cuda_device_attribute(CU_DEVICE_ATTRIBUTE_DMA_BUF_SUPPORTED).value_or(false);
#endif
#ifdef HOLOSCAN_VIDEOMASTER_HOST_DMABUF_RDMA
  support.host_dma_buf_built = true;
  support.device_host_dma_buf =
      cuda_device_attribute(CU_DEVICE_ATTRIBUTE_HOST_ALLOC_DMA_BUF_SUPPORTED).value_or(false);
#endif
  return support;
}

bool VideoMasterBase::open_stream() {
  HOLOSCAN_LOG_INFO("Opening {} stream on channel {}", _is_input ? "input" : "output",
                    _channel_index);
  Deltacast::Helper::ApiSuccess success;

  const auto &id_to_channel_type_prop =
      _is_input ? id_to_rx_channel_type_prop : id_to_tx_channel_type_prop;
  const auto &id_to_stream_type = _is_input ? id_to_rx_stream_type : id_to_tx_stream_type;
  if (id_to_channel_type_prop.find(_channel_index) == id_to_channel_type_prop.end() ||
      id_to_stream_type.find(_channel_index) == id_to_stream_type.end()) {
    HOLOSCAN_LOG_ERROR("Invalid stream id ({})", _channel_index);
    return false;
  }

  success = VHD_GetBoardProperty(*board_handle(), id_to_channel_type_prop.at(_channel_index),
                                 (ULONG *)&_channel_type);

  if (!success) {
    HOLOSCAN_LOG_ERROR("Failed to retrieve channel type");
    return false;
  }

  switch (_channel_type) {
    case VHD_CHNTYPE_HDSDI:
    case VHD_CHNTYPE_3GSDI:
    case VHD_CHNTYPE_12GSDI:
      video_information = std::make_unique<Deltacast::Helper::SdiVideoInformation>();
      break;
    case VHD_CHNTYPE_HDMI_TMDS:
    case VHD_CHNTYPE_HDMI_FRL3:
    case VHD_CHNTYPE_HDMI_FRL4:
    case VHD_CHNTYPE_HDMI_FRL5:
    case VHD_CHNTYPE_HDMI_FRL6:
    case VHD_CHNTYPE_DISPLAYPORT:
      video_information = std::make_unique<Deltacast::Helper::DvVideoInformation>();
      break;
    default:
      break;
  }

  if (!video_information) {
    HOLOSCAN_LOG_ERROR("Unsupported channel type");
    return false;
  }

  _stream_handle = std::move(
      Deltacast::Helper::get_stream_handle(*_board_handle, id_to_stream_type.at(_channel_index),
                                           video_information->get_stream_processing_mode()));

  set_loopback_state(false);

  if (!_stream_handle) {
    HOLOSCAN_LOG_ERROR("Failed to open stream handle");
    return false;
  }

  video_format = {};

  HOLOSCAN_LOG_INFO("{} stream successfully opened.",
                    VHD_STREAMTYPE_ToString(id_to_stream_type.at(_channel_index)));

  return true;
}

bool VideoMasterBase::configure_stream() {
  bool success_b = true;
  success_b = holoscan_log_on_error(
      Deltacast::Helper::ApiSuccess{VHD_SetStreamProperty(
          *stream_handle(), VHD_CORE_SP_BUFFER_PACKING, VHD_BUFPACK_VIDEO_RGB_32)},
      "Failed to set stream type");
  if (!success_b) {
    return false;
  }

  if (!video_information->get_video_format(stream_handle())->progressive) {
    success_b = holoscan_log_on_error(Deltacast::Helper::ApiSuccess{VHD_SetStreamProperty(
                                          *stream_handle(), VHD_CORE_SP_FIELD_MERGE, TRUE)},
                                      "Failed to set field merge property");
    if (!success_b) {
      return false;
    }
  }

  if (_is_input) {
    auto success_opt = video_information->set_stream_properties_values(
        *_stream_handle, video_information->get_stream_properties_values(*_stream_handle));

    if (!success_opt.has_value() || !success_opt.value()) {
      HOLOSCAN_LOG_ERROR("Failed to set stream properties");
      return false;
    }
  }

  const auto &id_to_stream_type = _is_input ? id_to_rx_stream_type : id_to_tx_stream_type;
  video_format = video_information->get_video_format(*_stream_handle).value();
  HOLOSCAN_LOG_INFO("{} configured in {}x{}@{}",
                    VHD_STREAMTYPE_ToString(id_to_stream_type.at(_channel_index)),
                    video_format.width, video_format.height, video_format.framerate);

  return true;
}

bool VideoMasterBase::init_buffers() {
  HOLOSCAN_LOG_INFO("Initializing {} buffers", _is_input ? "input" : "output");
  if (_use_rdma) {
    HOLOSCAN_LOG_INFO("RDMA enabled: video buffers in CUDA device {} {}, shared through {}",
                      _dev_id, _is_igpu ? "pinned host memory" : "memory",
                      rdma_path_name(_rdma_path));
  } else {
    HOLOSCAN_LOG_INFO("RDMA disabled: video buffers in host memory, copied to/from CUDA device {}",
                      _dev_id);
  }
  std::vector<ULONG> buffer_sizes;
  free_buffers();

  if (_use_rdma || _is_input) {
    for (auto &slot : gpu_buffers) slot.resize(video_information->get_nb_buffer_types());
  }

  if (!_use_rdma) {
    for (auto &slot : system_buffers) slot.resize(video_information->get_nb_buffer_types());
  }

  Deltacast::Helper::ApiSuccess success;
  success = VHD_InitApplicationBuffers(*stream_handle());
  if (!success) {
    HOLOSCAN_LOG_ERROR("Failed to init application buffers");
    return false;
  }

  buffer_sizes.resize(video_information->get_nb_buffer_types());
  HOLOSCAN_LOG_DEBUG("Buffer types count: {}, Slots count: {}",
                     video_information->get_nb_buffer_types(), gpu_buffers.size());

  for (int buffer_type_index = 0; buffer_type_index < video_information->get_nb_buffer_types();
       buffer_type_index++) {
    VHD_GetApplicationBuffersSize(*stream_handle(), buffer_type_index,
                                  &buffer_sizes[buffer_type_index]);
    HOLOSCAN_LOG_DEBUG("Buffer type {}: size = {} bytes", buffer_type_index,
                       buffer_sizes[buffer_type_index]);
    if (!buffer_sizes[buffer_type_index]) continue;

    HOLOSCAN_LOG_DEBUG("Is IGPU: {}", _is_igpu);
    for (int slot_index = 0; slot_index < gpu_buffers.size(); slot_index++) {
      if ((buffer_type_index == video_information->get_buffer_type() && _use_rdma) || _is_input) {
        cudaError_t cuda_error;
        if (buffer_type_index == video_information->get_buffer_type() && _use_rdma) {
          if (!allocate_rdma_buffer(slot_index, buffer_sizes[buffer_type_index])) return false;
        } else if (_is_igpu) {
          HOLOSCAN_LOG_DEBUG(
              "Trying to allocate Slot {}, Buffer type {}: "
              "CUDA host alloc (iGPU) - {} bytes",
              slot_index, buffer_type_index, buffer_sizes[buffer_type_index]);
          cuda_error = cudaHostAlloc(&gpu_buffers[slot_index][buffer_type_index],
                                     buffer_sizes[buffer_type_index], cudaHostAllocDefault);
          if (cuda_error != cudaSuccess) {
            HOLOSCAN_LOG_ERROR("CUDA host allocation failed: {}", cudaGetErrorString(cuda_error));
            return false;
          }
        } else {
          HOLOSCAN_LOG_DEBUG(
              "Trying to allocate Slot {}, Buffer type {}: "
              "CUDA device alloc - {} bytes",
              slot_index, buffer_type_index, buffer_sizes[buffer_type_index]);
          cuda_error = cudaMalloc(&gpu_buffers[slot_index][buffer_type_index],
                                  buffer_sizes[buffer_type_index]);
          if (cuda_error != cudaSuccess) {
            HOLOSCAN_LOG_ERROR("CUDA device allocation failed: {}", cudaGetErrorString(cuda_error));
            return false;
          }
        }
      }
      if (buffer_type_index == video_information->get_buffer_type() && !_use_rdma) {
        HOLOSCAN_LOG_DEBUG(
            "Trying to allocate Slot {}, Buffer type {}: "
            "posix_memalign alloc for VideoMaster DMA - {} bytes",
            slot_index, buffer_type_index, buffer_sizes[buffer_type_index]);
        if (posix_memalign((void **)&system_buffers[slot_index][buffer_type_index], 4096,
                           buffer_sizes[buffer_type_index])) {
          HOLOSCAN_LOG_ERROR("posix_memalign failed for system buffers");
          return false;
        }
      }
    }
  }

  for (int slot_index = 0; slot_index < slot_handles.size(); slot_index++) {
    HOLOSCAN_LOG_DEBUG("Creating slot {}/{}", slot_index + 1, slot_handles.size());
    std::vector<VHD_APPLICATION_BUFFER_DESCRIPTOR> raw_buffer_pointer;
    for (int buffer_type_index = 0; buffer_type_index < video_information->get_nb_buffer_types();
         buffer_type_index++) {
      // Zero-initialize: VideoMaster SDK 6.39 rejects unknown descriptor types (VHDERR_BADARG)
      // and adds members (pUserContext, Descriptor) that must not hold garbage.
      VHD_APPLICATION_BUFFER_DESCRIPTOR desc = {};
      desc.Size = sizeof(VHD_APPLICATION_BUFFER_DESCRIPTOR);

      // Use system buffers for VideoMaster DMA in non-RDMA mode, GPU buffers otherwise
      if (buffer_type_index == video_information->get_buffer_type() && !_use_rdma) {
        desc.pBuffer =
            (buffer_sizes[buffer_type_index] ? system_buffers[slot_index][buffer_type_index]
                                             : nullptr);
      } else {
        desc.pBuffer = (buffer_sizes[buffer_type_index] ? gpu_buffers[slot_index][buffer_type_index]
                                                        : nullptr);
      }
      desc.RDMAEnabled = (buffer_type_index == video_information->get_buffer_type() && _use_rdma);
      if (desc.RDMAEnabled && _rdma_path == RdmaPath::kDmaBuf) {
        set_dma_buf_descriptor(desc, slot_index);
      }
      HOLOSCAN_LOG_DEBUG("  Buffer type {}: ptr={}, RDMA={}", buffer_type_index,
                         (void *)desc.pBuffer, desc.RDMAEnabled);

      raw_buffer_pointer.push_back(desc);
    }
    HOLOSCAN_LOG_DEBUG("Creating slot with {} buffer types", raw_buffer_pointer.size());
    success =
        VHD_CreateSlotEx(*stream_handle(), raw_buffer_pointer.data(), &slot_handles[slot_index]);
    if (!success) {
      HOLOSCAN_LOG_ERROR("Failed to create slot.");
      return false;
    }

    if (_is_input) {
      success = VHD_QueueInSlot(slot_handles[slot_index]);
      if (!success) {
        HOLOSCAN_LOG_ERROR("Failed to queue slot");
        return false;
      }
      HOLOSCAN_LOG_DEBUG("Slot {} queued for input", slot_index);
    }
  }

  HOLOSCAN_LOG_INFO("Buffers initialized successfully ({} slots)", NB_SLOTS);
  return true;
}

bool VideoMasterBase::allocate_rdma_buffer(uint32_t slot_index, ULONG size) {
  const size_t aligned_size = align_up(size, RDMA_BUFFER_ALIGNMENT);
  if (_is_igpu) return allocate_host_rdma_buffer(slot_index, aligned_size);
  return allocate_device_rdma_buffer(slot_index, aligned_size);
}

bool VideoMasterBase::allocate_device_rdma_buffer(uint32_t slot_index, size_t size) {
  BYTE *&buffer = gpu_buffers[slot_index][video_information->get_buffer_type()];
  cudaError_t cuda_error = cudaMalloc(&buffer, size);
  if (cuda_error != cudaSuccess) {
    HOLOSCAN_LOG_ERROR("CUDA device allocation failed: {}", cudaGetErrorString(cuda_error));
    return false;
  }
  if (reinterpret_cast<uintptr_t>(buffer) % RDMA_BUFFER_ALIGNMENT != 0) {
    HOLOSCAN_LOG_ERROR("CUDA buffer {} is not aligned on {} bytes as required for RDMA",
                       static_cast<void *>(buffer), RDMA_BUFFER_ALIGNMENT);
    return false;
  }
  // Disables the CUDA copy optimizations that could race with the board DMA.
  unsigned int sync_memops = 1;
  CUresult result = cuPointerSetAttribute(&sync_memops, CU_POINTER_ATTRIBUTE_SYNC_MEMOPS,
                                          reinterpret_cast<CUdeviceptr>(buffer));
  if (result != CUDA_SUCCESS) {
    HOLOSCAN_LOG_ERROR("Failed to set SYNC_MEMOPS on the RDMA buffer: {}",
                       cuda_driver_error_string(result));
    return false;
  }
  if (_rdma_path != RdmaPath::kDmaBuf) return true;
  return export_dma_buf(slot_index, reinterpret_cast<CUdeviceptr>(buffer), size);
}

bool VideoMasterBase::allocate_host_rdma_buffer(uint32_t slot_index, size_t size) {
  BYTE *&buffer = gpu_buffers[slot_index][video_information->get_buffer_type()];
  cudaError_t cuda_error = cudaHostAlloc(&buffer, size, cudaHostAllocMapped);
  if (cuda_error != cudaSuccess) {
    HOLOSCAN_LOG_ERROR("CUDA host allocation failed: {}", cudaGetErrorString(cuda_error));
    return false;
  }
  void *device_pointer = nullptr;
  cuda_error = cudaHostGetDevicePointer(&device_pointer, buffer, 0);
  if (cuda_error != cudaSuccess) {
    HOLOSCAN_LOG_ERROR("Failed to map the RDMA host buffer in the GPU: {}",
                       cudaGetErrorString(cuda_error));
    return false;
  }
  return export_dma_buf(slot_index, reinterpret_cast<CUdeviceptr>(device_pointer), size);
}

bool VideoMasterBase::export_dma_buf(uint32_t slot_index, CUdeviceptr buffer, size_t size) {
#ifdef HOLOSCAN_VIDEOMASTER_DMABUF_RDMA
  int fd = -1;
  CUresult result =
      cuMemGetHandleForAddressRange(&fd, buffer, size, CU_MEM_RANGE_HANDLE_TYPE_DMA_BUF_FD, 0);
  if (result != CUDA_SUCCESS) {
    HOLOSCAN_LOG_ERROR("Failed to export the RDMA buffer as a dma-buf: {}",
                       cuda_driver_error_string(result));
    return false;
  }
  _dma_buf_fds[slot_index].reset(fd);
  return true;
#else
  return false;
#endif
}

void VideoMasterBase::set_dma_buf_descriptor(VHD_APPLICATION_BUFFER_DESCRIPTOR &desc,
                                             uint32_t slot_index) const {
#ifdef HOLOSCAN_VIDEOMASTER_DMABUF_RDMA
  desc.Type = VHD_APPLICATION_BUFFER_DESCRIPTOR_TYPE_DMABUF;
  desc.Descriptor.DmaBuf.Fd = _dma_buf_fds[slot_index].get();
#endif
}

void VideoMasterBase::free_buffers() {
  HOLOSCAN_LOG_DEBUG("Freeing buffers");
  for (auto &fd : _dma_buf_fds) fd.reset();

  // Free GPU buffers (always allocated)
  for (int slot_index = 0; slot_index < gpu_buffers.size(); slot_index++) {
    for (int buffer_type_index = 0; buffer_type_index < gpu_buffers[slot_index].size();
         buffer_type_index++) {
      if (gpu_buffers[slot_index][buffer_type_index] != nullptr) {
        if (_is_igpu) {
          cudaError_t cuda_error = cudaFreeHost(gpu_buffers[slot_index][buffer_type_index]);
          if (cuda_error != cudaSuccess) {
            HOLOSCAN_LOG_ERROR("CUDA host free failed for slot {}, buffer type {}: {}", slot_index,
                               buffer_type_index, cudaGetErrorString(cuda_error));
          } else {
            HOLOSCAN_LOG_DEBUG("Freed CUDA host buffer for slot {}, buffer type {}", slot_index,
                               buffer_type_index);
          }
        } else {
          cudaError_t cuda_error = cudaFree(gpu_buffers[slot_index][buffer_type_index]);
          if (cuda_error != cudaSuccess) {
            HOLOSCAN_LOG_ERROR("CUDA device free failed for slot {}, buffer type {}: {}",
                               slot_index, buffer_type_index, cudaGetErrorString(cuda_error));
          } else {
            HOLOSCAN_LOG_DEBUG("Freed CUDA device buffer for slot {}, buffer type {}", slot_index,
                               buffer_type_index);
          }
        }
        gpu_buffers[slot_index][buffer_type_index] = nullptr;
      }
    }
  }

  // Free system buffers (only allocated in non-RDMA mode)
  for (int slot_index = 0; slot_index < system_buffers.size(); slot_index++) {
    for (int buffer_type_index = 0; buffer_type_index < system_buffers[slot_index].size();
         buffer_type_index++) {
      if (system_buffers[slot_index][buffer_type_index] != nullptr) {
        free(system_buffers[slot_index][buffer_type_index]);
        HOLOSCAN_LOG_DEBUG("Freed system buffer for slot {}, buffer type {}", slot_index,
                           buffer_type_index);
        system_buffers[slot_index][buffer_type_index] = nullptr;
      }
    }
  }
}

bool VideoMasterBase::start_stream() {
  const auto &id_to_stream_type = _is_input ? id_to_rx_stream_type : id_to_tx_stream_type;

  Deltacast::Helper::ApiSuccess success;
  if (!(success = VHD_StartStream(*stream_handle()))) {
    HOLOSCAN_LOG_ERROR("Could not start stream {}",
                       VHD_STREAMTYPE_ToString(id_to_stream_type.at(_channel_index)));
    return false;
  }

  HOLOSCAN_LOG_INFO("{} stream successfully started.",
                    VHD_STREAMTYPE_ToString(id_to_stream_type.at(_channel_index)));

  return true;
}

bool VideoMasterBase::holoscan_log_on_error(Deltacast::Helper::ApiSuccess result,
                                            const std::string &message) {
  bool result_b = static_cast<bool>(result);
  if (!result_b) {
    auto error_code = result.error_code();
    std::string error_message =
        message + " - Error: " + Deltacast::Helper::enum_to_string(error_code);
    HOLOSCAN_LOG_ERROR(error_message.c_str());
  }
  return result_b;
}

bool VideoMasterBase::signal_present() {
  const std::unordered_map<uint32_t, VHD_CORE_BOARDPROPERTY> id_to_rx_status_prop = {
      {0, VHD_CORE_BP_RX0_STATUS}, {1, VHD_CORE_BP_RX1_STATUS},   {2, VHD_CORE_BP_RX2_STATUS},
      {3, VHD_CORE_BP_RX3_STATUS}, {4, VHD_CORE_BP_RX4_STATUS},   {5, VHD_CORE_BP_RX5_STATUS},
      {6, VHD_CORE_BP_RX6_STATUS}, {7, VHD_CORE_BP_RX7_STATUS},   {8, VHD_CORE_BP_RX8_STATUS},
      {9, VHD_CORE_BP_RX9_STATUS}, {10, VHD_CORE_BP_RX10_STATUS}, {11, VHD_CORE_BP_RX11_STATUS},
  };
  ULONG status;
  Deltacast::Helper::ApiSuccess success;

  success = VHD_GetBoardProperty(*board_handle(), id_to_rx_status_prop.at(_channel_index), &status);
  if (!success) {
    HOLOSCAN_LOG_ERROR("Failed to retrieve rx status");
    return false;
  }

  return !(status & VHD_CORE_RXSTS_UNLOCKED);
}

bool VideoMasterBase::set_loopback_state(bool state) {
  ULONG has_passive_loopback = FALSE;
  ULONG has_active_loopback = FALSE;
  ULONG has_firmware_loopback = FALSE;
  bool success_b = true;

  success_b = success_b &
              holoscan_log_on_error(
                  Deltacast::Helper::ApiSuccess{VHD_GetBoardCapability(
                      *board_handle(), VHD_CORE_BOARD_CAP_PASSIVE_LOOPBACK, &has_passive_loopback)},
                  "Failed to retrieve passive loopback capability");

  success_b = success_b &
              holoscan_log_on_error(
                  Deltacast::Helper::ApiSuccess{VHD_GetBoardCapability(
                      *board_handle(), VHD_CORE_BOARD_CAP_ACTIVE_LOOPBACK, &has_active_loopback)},
                  "Failed to retrieve active loopback capability");

  success_b =
      success_b & holoscan_log_on_error(Deltacast::Helper::ApiSuccess{VHD_GetBoardCapability(
                                            *board_handle(), VHD_CORE_BOARD_CAP_FIRMWARE_LOOPBACK,
                                            &has_firmware_loopback)},
                                        "Failed to retrieve firmware loopback capability");

  if (has_firmware_loopback &&
      id_to_firmware_loopback_prop.find(_channel_index) != id_to_firmware_loopback_prop.end()) {
    success_b = holoscan_log_on_error(
        Deltacast::Helper::ApiSuccess{VHD_SetBoardProperty(
            *board_handle(), id_to_firmware_loopback_prop.at(_channel_index), state)},
        "Failed to set firmware loopback state");

    return success_b;
  } else if (has_active_loopback &&
             id_to_active_loopback_prop.find(_channel_index) != id_to_active_loopback_prop.end()) {
    success_b = holoscan_log_on_error(
        Deltacast::Helper::ApiSuccess{VHD_SetBoardProperty(
            *board_handle(), id_to_active_loopback_prop.at(_channel_index), state)},
        "Failed to set active loopback state");

    return success_b;
  } else if (has_passive_loopback && id_to_passive_loopback_prop.find(_channel_index) !=
                                         id_to_passive_loopback_prop.end()) {
    success_b = holoscan_log_on_error(
        Deltacast::Helper::ApiSuccess{VHD_SetBoardProperty(
            *board_handle(), id_to_passive_loopback_prop.at(_channel_index), state)},
        "Failed to set passive loopback state");
    return success_b;
  }
  return true;
}

}  // namespace holoscan::ops
