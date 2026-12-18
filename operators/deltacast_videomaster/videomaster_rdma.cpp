/*
 * SPDX-FileCopyrightText: Copyright (c) 2026, DELTACAST.TV. All rights reserved.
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
#include "videomaster_rdma.hpp"

#include <unistd.h>

#include <stdexcept>
#include <utility>
#include <vector>

namespace holoscan::ops {

namespace {

std::optional<std::string> nvidia_p2p_unavailable_reason(const RdmaSupport& support) {
  if (support.integrated_gpu) return "the CUDA device is an integrated GPU";
  if (support.board_nvidia_p2p == false) {
    return "the board driver does not support it (driver not installed in rdma mode)";
  }
  return std::nullopt;
}

std::optional<std::string> dma_buf_unavailable_reason(const RdmaSupport& support) {
  if (!support.dma_buf_built) {
    return "the operator was built without it (needs VideoMaster SDK 6.39+ and CUDA 11.7+)";
  }
  if (support.integrated_gpu && !support.host_dma_buf_built) {
    return "the operator was built without host memory support, needed by integrated GPUs (needs "
           "CUDA 13+)";
  }
  if (!support.board_dma_buf) return "the board driver does not support it";
  const bool device_support =
      support.integrated_gpu ? support.device_host_dma_buf : support.device_dma_buf;
  if (!device_support) return "the CUDA device does not support it";
  return std::nullopt;
}

std::string join(const std::vector<std::string>& parts, const std::string& separator) {
  std::string joined;
  for (const auto& part : parts) joined += (joined.empty() ? "" : separator) + part;
  return joined;
}

}  // namespace

RdmaType parse_rdma_type(const std::string& name) {
  if (name == "auto") return RdmaType::kAuto;
  if (name == "nvidia_p2p") return RdmaType::kNvidiaP2p;
  if (name == "dmabuf") return RdmaType::kDmaBuf;
  throw std::invalid_argument("Invalid rdma_type '" + name +
                              "': expected 'auto', 'nvidia_p2p' or 'dmabuf'");
}

std::string rdma_path_name(RdmaPath path) {
  switch (path) {
    case RdmaPath::kNvidiaP2p:
      return "nv-p2p";
    case RdmaPath::kDmaBuf:
      return "dma-buf";
    default:
      return "none";
  }
}

RdmaSelection select_rdma_path(RdmaType type, const RdmaSupport& support) {
  std::vector<std::string> reasons;
  if (type != RdmaType::kDmaBuf) {
    auto reason = nvidia_p2p_unavailable_reason(support);
    if (!reason) return {RdmaPath::kNvidiaP2p, {}};
    reasons.push_back("nv-p2p: " + *reason);
  }
  if (type != RdmaType::kNvidiaP2p) {
    auto reason = dma_buf_unavailable_reason(support);
    if (!reason) return {RdmaPath::kDmaBuf, {}};
    reasons.push_back("dma-buf: " + *reason);
  }
  return {RdmaPath::kNone, join(reasons, "; ")};
}

UniqueFd::UniqueFd(UniqueFd&& other) noexcept : _fd(std::exchange(other._fd, -1)) {}

UniqueFd& UniqueFd::operator=(UniqueFd&& other) noexcept {
  if (this != &other) reset(std::exchange(other._fd, -1));
  return *this;
}

void UniqueFd::reset(int fd) {
  if (_fd >= 0) close(_fd);
  _fd = fd;
}

}  // namespace holoscan::ops
