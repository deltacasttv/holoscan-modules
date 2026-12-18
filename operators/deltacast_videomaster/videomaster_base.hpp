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
#ifndef HOLOSCAN_OPERATORS_VIDEOMASTER_BASE_HPP_
#define HOLOSCAN_OPERATORS_VIDEOMASTER_BASE_HPP_

#include <cuda.h>

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "VideoMasterAPIHelper/VideoInformation/core.hpp"
#include "VideoMasterAPIHelper/handle_manager.hpp"
#include "VideoMasterHD_ApplicationBuffers.h"
#include "VideoMasterHD_Core.h"
#include "holoscan/holoscan.hpp"
#include "videomaster_rdma.hpp"

namespace holoscan::ops {

class VideoMasterBase {
 public:
  VideoMasterBase(bool is_input, uint32_t board_index, uint32_t channel_index,
                  bool use_rdma = false, int32_t dev_id = 0, RdmaType rdma_type = RdmaType::kAuto);
  ~VideoMasterBase();

  static constexpr uint32_t SLOT_TIMEOUT = 100;
  static constexpr uint32_t NB_SLOTS = 4;

  bool configure_board();
  void select_rdma_path();
  bool open_stream();
  bool configure_stream();
  bool init_buffers();
  bool start_stream();
  bool holoscan_log_on_error(Deltacast::Helper::ApiSuccess result, const std::string& message);
  void stop_stream();
  bool signal_present();
  bool set_loopback_state(bool state);
  // The CUDA device is per thread, and operator methods run on scheduler threads.
  bool set_cuda_device();

  Deltacast::Helper::BoardHandle& board_handle() { return *_board_handle; }
  Deltacast::Helper::StreamHandle& stream_handle() { return *_stream_handle; }
  const bool is_igpu() const { return _is_igpu; }
  bool use_rdma() const { return _use_rdma; }
  bool video_buffers_in_device_memory() const { return _use_rdma && !_is_igpu; }

  std::unique_ptr<Deltacast::Helper::VideoInformation> video_information;
  std::array<std::vector<BYTE*>, NB_SLOTS> gpu_buffers;
  std::array<std::vector<BYTE*>, NB_SLOTS> system_buffers;
  std::array<HANDLE, NB_SLOTS> slot_handles;
  Deltacast::Helper::VideoFormat video_format;

 private:
  bool _is_input;
  bool _is_igpu = false;
  VHD_CHANNELTYPE _channel_type = NB_VHD_CHANNELTYPE;
  uint32_t _board_index;
  uint32_t _channel_index;
  bool _use_rdma;
  int32_t _dev_id;
  RdmaType _rdma_type;
  RdmaPath _rdma_path = RdmaPath::kNone;

  void init_cuda_device();
  void log_cuda_rdma_support() const;
  std::optional<bool> cuda_device_attribute(CUdevice_attribute attribute) const;
  void log_board_rdma_capabilities();
  std::optional<bool> board_capability(ULONG capability);
  RdmaSupport query_rdma_support();
  bool allocate_rdma_buffer(uint32_t slot_index, ULONG size);
  bool allocate_device_rdma_buffer(uint32_t slot_index, size_t size);
  bool allocate_host_rdma_buffer(uint32_t slot_index, size_t size);
  bool export_dma_buf(uint32_t slot_index, CUdeviceptr buffer, size_t size);
  void set_dma_buf_descriptor(VHD_APPLICATION_BUFFER_DESCRIPTOR& desc, uint32_t slot_index) const;
  void free_buffers();
  // Declared before the stream handle so that the fds outlive the slots that import them.
  std::array<UniqueFd, NB_SLOTS> _dma_buf_fds;
  std::unique_ptr<Deltacast::Helper::BoardHandle> _board_handle;
  std::unique_ptr<Deltacast::Helper::StreamHandle> _stream_handle;
};

}  // namespace holoscan::ops

#endif  // HOLOSCAN_OPERATORS_VIDEOMASTER_BASE_HPP_
