/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Deltacast / NVIDIA. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 */

#include <fcntl.h>
#include <gtest/gtest.h>

#include <deltacast_videomaster/videomaster_rdma.hpp>
#include <stdexcept>

using holoscan::ops::parse_rdma_type;
using holoscan::ops::RdmaPath;
using holoscan::ops::RdmaSupport;
using holoscan::ops::RdmaType;
using holoscan::ops::select_rdma_path;
using holoscan::ops::UniqueFd;

namespace {

RdmaSupport discrete_gpu_with_dma_buf() {
  RdmaSupport support;
  support.board_nvidia_p2p = false;
  support.board_dma_buf = true;
  support.device_dma_buf = true;
  support.dma_buf_built = true;
  return support;
}

RdmaSupport discrete_gpu_with_nvidia_p2p_and_dma_buf() {
  RdmaSupport support = discrete_gpu_with_dma_buf();
  support.board_nvidia_p2p = true;
  return support;
}

RdmaSupport integrated_gpu_with_host_dma_buf() {
  RdmaSupport support;
  support.integrated_gpu = true;
  support.board_nvidia_p2p = false;
  support.board_dma_buf = true;
  support.device_host_dma_buf = true;
  support.dma_buf_built = true;
  support.host_dma_buf_built = true;
  return support;
}

}  // namespace

TEST(RdmaSelection, ParsesRdmaTypes) {
  EXPECT_EQ(parse_rdma_type("auto"), RdmaType::kAuto);
  EXPECT_EQ(parse_rdma_type("nvidia_p2p"), RdmaType::kNvidiaP2p);
  EXPECT_EQ(parse_rdma_type("dmabuf"), RdmaType::kDmaBuf);
  EXPECT_THROW(parse_rdma_type("dma-buf"), std::invalid_argument);
}

TEST(RdmaSelection, AutoPrefersNvidiaP2pWhenBothAreAvailable) {
  EXPECT_EQ(select_rdma_path(RdmaType::kAuto, discrete_gpu_with_nvidia_p2p_and_dma_buf()).path,
            RdmaPath::kNvidiaP2p);
}

TEST(RdmaSelection, AutoFallsBackToDmaBufWithoutNvidiaP2p) {
  EXPECT_EQ(select_rdma_path(RdmaType::kAuto, discrete_gpu_with_dma_buf()).path, RdmaPath::kDmaBuf);
}

TEST(RdmaSelection, ForcedDmaBufIsSelectedEvenWithNvidiaP2p) {
  EXPECT_EQ(select_rdma_path(RdmaType::kDmaBuf, discrete_gpu_with_nvidia_p2p_and_dma_buf()).path,
            RdmaPath::kDmaBuf);
}

TEST(RdmaSelection, UnknownBoardNvidiaP2pSupportKeepsNvidiaP2p) {
  RdmaSupport support;
  EXPECT_EQ(select_rdma_path(RdmaType::kAuto, support).path, RdmaPath::kNvidiaP2p);
}

TEST(RdmaSelection, ForcedNvidiaP2pFailsWhenTheBoardDoesNotSupportIt) {
  auto selection = select_rdma_path(RdmaType::kNvidiaP2p, discrete_gpu_with_dma_buf());
  EXPECT_EQ(selection.path, RdmaPath::kNone);
  EXPECT_NE(selection.unavailable_reason.find("nv-p2p"), std::string::npos);
}

TEST(RdmaSelection, FailsWithEveryReasonWhenNoPathIsAvailable) {
  RdmaSupport support;
  support.integrated_gpu = true;
  auto selection = select_rdma_path(RdmaType::kAuto, support);
  EXPECT_EQ(selection.path, RdmaPath::kNone);
  EXPECT_NE(selection.unavailable_reason.find("nv-p2p"), std::string::npos);
  EXPECT_NE(selection.unavailable_reason.find("dma-buf"), std::string::npos);
}

TEST(RdmaSelection, DmaBufNeedsTheDeviceAttribute) {
  RdmaSupport support = discrete_gpu_with_dma_buf();
  support.device_dma_buf = false;
  EXPECT_EQ(select_rdma_path(RdmaType::kDmaBuf, support).path, RdmaPath::kNone);
}

TEST(RdmaSelection, IntegratedGpuUsesDmaBufOnHostMemory) {
  RdmaSupport support = integrated_gpu_with_host_dma_buf();
  EXPECT_EQ(select_rdma_path(RdmaType::kAuto, support).path, RdmaPath::kDmaBuf);
}

TEST(RdmaSelection, IntegratedGpuNeedsTheHostMemoryAttribute) {
  RdmaSupport support = integrated_gpu_with_host_dma_buf();
  support.device_host_dma_buf = false;
  support.device_dma_buf = true;
  EXPECT_EQ(select_rdma_path(RdmaType::kAuto, support).path, RdmaPath::kNone);
}

TEST(RdmaSelection, IntegratedGpuNeedsHostDmaBufInTheBuild) {
  RdmaSupport support = integrated_gpu_with_host_dma_buf();
  support.host_dma_buf_built = false;
  auto selection = select_rdma_path(RdmaType::kDmaBuf, support);
  EXPECT_EQ(selection.path, RdmaPath::kNone);
  EXPECT_NE(selection.unavailable_reason.find("CUDA 13"), std::string::npos);
}

TEST(RdmaSelection, IntegratedGpuRejectsForcedNvidiaP2p) {
  EXPECT_EQ(select_rdma_path(RdmaType::kNvidiaP2p, integrated_gpu_with_host_dma_buf()).path,
            RdmaPath::kNone);
}

TEST(UniqueFd, ClosesTheFileDescriptorOnReset) {
  UniqueFd fd(open("/dev/null", O_RDONLY));
  const int raw_fd = fd.get();
  ASSERT_GE(raw_fd, 0);
  fd.reset();
  EXPECT_EQ(fd.get(), -1);
  EXPECT_EQ(fcntl(raw_fd, F_GETFD), -1);
}
