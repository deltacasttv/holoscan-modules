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
#ifndef HOLOSCAN_OPERATORS_VIDEOMASTER_RDMA_HPP_
#define HOLOSCAN_OPERATORS_VIDEOMASTER_RDMA_HPP_

#include <optional>
#include <string>

namespace holoscan::ops {

enum class RdmaType { kAuto, kNvidiaP2p, kDmaBuf };

enum class RdmaPath { kNone, kNvidiaP2p, kDmaBuf };

struct RdmaSupport {
  bool integrated_gpu = false;
  std::optional<bool> board_nvidia_p2p;
  bool board_dma_buf = false;
  bool device_dma_buf = false;
  bool device_host_dma_buf = false;
  bool dma_buf_built = false;
  bool host_dma_buf_built = false;
};

struct RdmaSelection {
  RdmaPath path = RdmaPath::kNone;
  std::string unavailable_reason;
};

RdmaType parse_rdma_type(const std::string& name);
std::string rdma_path_name(RdmaPath path);
RdmaSelection select_rdma_path(RdmaType type, const RdmaSupport& support);

class UniqueFd {
 public:
  UniqueFd() = default;
  explicit UniqueFd(int fd) : _fd(fd) {}
  UniqueFd(UniqueFd&& other) noexcept;
  UniqueFd& operator=(UniqueFd&& other) noexcept;
  UniqueFd(const UniqueFd&) = delete;
  UniqueFd& operator=(const UniqueFd&) = delete;
  ~UniqueFd() { reset(); }

  int get() const { return _fd; }
  void reset(int fd = -1);

 private:
  int _fd = -1;
};

}  // namespace holoscan::ops

#endif  // HOLOSCAN_OPERATORS_VIDEOMASTER_RDMA_HPP_
