# DELTACAST VideoMaster Operators

The DELTACAST VideoMaster operator provides functionality to capture and stream high-quality video streams from DELTACAST cards. It supports both SDI and HDMI input and output sources, enabling professional video capture in various formats and resolutions. DELTACAST VideoMaster operators are designed to work seamlessly with DELTACAST's hardware capabilities.

This library contains two operators:

- `VideoMasterSourceOp` (`videomaster_source`): Captures a signal from the DELTACAST capture card.
- `VideoMasterTransmitterOp` (`videomaster_transmitter`): Streams a signal through the DELTACAST capture card.

Hardware-free builds and tests run the real operators against the bundled mock VideoMaster SDK (`cmake/mock/VideoMasterHD/`) — see [`DEVELOPER.md`](../../DEVELOPER.md) for details.

## Requirements

To target real hardware:

- VideoMaster SDK from DELTACAST (≥ 6.25, ≥ 6.39 for GPUDirect RDMA through dma-buf).
- A compatible DELTACAST capture card.
- The DELTACAST driver, so the card is discoverable at runtime.

The module also ships a bundled mock VideoMaster SDK (`cmake/mock/VideoMasterHD/`), enabled by default, so the operators build and the sample apps run end-to-end without a card. See the top-level [`README.md`](../../README.md) and [`DEVELOPER.md`](../../DEVELOPER.md) for the mock-vs-real toggle (`-DVIDEOMASTER_USE_MOCK=ON|OFF`).

## Parameters

### videomaster_source

The following parameters can be configured for this operator:

| Parameter     | Type     | Description                                                                                          | Default |
| ------------- | -------- | ---------------------------------------------------------------------------------------------------- | ------- |
| `board`       | uint32_t | Index of the DELTACAST.TV board to use as source                                                     | 0       |
| `rdma`        | bool     | Use GPUDirect RDMA for the video buffers (see [GPUDirect RDMA](#gpudirect-rdma))                     | false   |
| `dev_id`      | int32_t  | Index of the CUDA device used for the video buffers (see `CUDA_VISIBLE_DEVICES`)                     | 0       |
| `rdma_type`   | string   | RDMA path when `rdma` is enabled: `auto`, `nvidia_p2p` or `dmabuf`                                   | auto    |
| `input`       | uint32_t | Index of the RX channel to use on the selected board                                                 | 0       |
| `width`       | uint32_t | Width of the input stream                                                                            | 1920    |
| `height`      | uint32_t | Height of the input stream                                                                           | 1080    |
| `progressive` | bool     | Interleaved or progressive                                                                           | true    |
| `framerate`   | uint32_t | Framerate of the input stream                                                                        | 60      |

### videomaster_transmitter

The following parameters can be configured for this operator:

| Parameter        | Type     | Description                                                                                          | Default |
| ---------------- | -------- | ---------------------------------------------------------------------------------------------------- | ------- |
| `board`          | uint32_t | Index of the DELTACAST.TV board to use as source                                                     | 0       |
| `rdma`           | bool     | Use GPUDirect RDMA for the video buffers (see [GPUDirect RDMA](#gpudirect-rdma))                     | false   |
| `dev_id`         | int32_t  | Index of the CUDA device used for the video buffers (see `CUDA_VISIBLE_DEVICES`)                     | 0       |
| `rdma_type`      | string   | RDMA path when `rdma` is enabled: `auto`, `nvidia_p2p` or `dmabuf`                                   | auto    |
| `output`         | uint32_t | Index of the TX channel to use on the selected board                                                 | 0       |
| `width`          | uint32_t | The width of the output stream                                                                       | 1920    |
| `height`         | uint32_t | The height of the output stream                                                                      | 1080    |
| `progressive`    | bool     | interleaved or progressive                                                                           | true    |
| `framerate`      | uint32_t | The framerate of the output stream                                                                   | 60      |
| `enable_overlay` | bool     | Is overlay provided by the card or not                                                               | false   |

## GPUDirect RDMA

With `rdma: true`, the board transfers the video frames directly to or from GPU memory, without a
copy through host memory. Two paths exist:

| Path | GPU | Memory | Requirements |
| ---- | --- | ------ | ------------ |
| nv-p2p | Discrete | CUDA device memory | DELTACAST driver installed in `rdma` or `rdma-nogpl` mode (see `switch-delta-driver-mode`), NVIDIA driver with the nv-p2p API (not available on NVIDIA SoCs such as IGX Thor) |
| dma-buf | Discrete | CUDA device memory | VideoMaster SDK ≥ 6.39, DELTACAST driver in `standard` or `rdma` mode, CUDA ≥ 11.7, NVIDIA open kernel modules |
| dma-buf | Integrated (IGX Thor) | Pinned host memory used by the GPU without copy | VideoMaster SDK ≥ 6.39, DELTACAST driver in `standard` or `rdma` mode, CUDA ≥ 13 |

`rdma_type` selects the path. `auto` uses nv-p2p with a discrete GPU when the board driver supports
it, and dma-buf otherwise, so existing nv-p2p setups keep the same path. `nvidia_p2p` and `dmabuf` force a path. When
`rdma` is enabled and the requested path is not available, the operator fails at start with the
reason (board capability, CUDA device attribute, integrated GPU, or a build without dma-buf support).

The operator logs the CUDA device it uses, the RDMA support of the device and of the board, and the
selected path.

### Selecting the GPU

`dev_id` is the index of the CUDA device, among the devices visible to the process. On IGX Thor,
CUDA exposes a single GPU per process: the integrated GPU by default, or the discrete GPU when
`CUDA_VISIBLE_DEVICES` is set to its UUID (given by `nvidia-smi -L`):

```bash
CUDA_VISIBLE_DEVICES=GPU-xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx ./deltacast_receiver
```

Holoviz can only display on the GPU that drives the desktop. On IGX Thor, the desktop runs on the
integrated GPU by default; see the
[IGX dGPU support guide](https://docs.nvidia.com/igx/user-guide/latest/SW/gpu/dgpu-support.html) to
move it to the discrete GPU.

## Building the operator

See [Building from Source](../../README.md#building-from-source) in the top-level README. The mock VideoMaster SDK is linked by default; pass `-DVIDEOMASTER_USE_MOCK=OFF -DVIDEOMASTER_SDK_DIR=<path>` to link against the real SDK.

`VIDEOMASTER_SDK_DIR` is optional. Use it only when the SDK is installed in a non-default location. For the full SDK detection order and examples, see the top-level [DELTACAST.TV VideoMaster SDK](../../README.md#deltacasttv-videomaster-sdk) section.

## Tests

Hardware validation on IGX Thor (integrated GPU and RTX PRO 6000 discrete GPU) and IGX Orin (RTX A6000
discrete GPU) with a DELTA-12G-elp-key 11, VideoMaster SDK 6.39 and Holoscan SDK 4.6, SDI 1080p60.
`endoscopy_tool_tracking` is the Python application of the HoloHub `archive-4x` branch, without overlay:

| Application             | Platform | GPU        | Configuration                       | Result |
| ----------------------- | -------- | ---------- | ----------------------------------- | ------ |
| deltacast_transmitter   | IGX Thor | Integrated | TX0 / ~~RDMA~~                      | PASSED |
| deltacast_transmitter   | IGX Thor | Integrated | TX0 / RDMA (dma-buf, host memory)   | PASSED |
| deltacast_transmitter   | IGX Thor | Discrete   | TX0 / ~~RDMA~~                      | PASSED |
| deltacast_transmitter   | IGX Thor | Discrete   | TX0 / RDMA (dma-buf, device memory) | PASSED |
| deltacast_transmitter   | IGX Orin | Discrete   | TX0 / ~~RDMA~~                      | PASSED |
| deltacast_transmitter   | IGX Orin | Discrete   | TX0 / RDMA (nv-p2p)                 | PASSED |
| deltacast_transmitter   | IGX Orin | Discrete   | TX0 / RDMA (dma-buf, device memory) | PASSED |
| deltacast_receiver      | IGX Thor | Integrated | RX0 / ~~RDMA~~                      | PASSED |
| deltacast_receiver      | IGX Thor | Integrated | RX0 / RDMA (dma-buf, host memory)   | PASSED |
| deltacast_receiver      | IGX Thor | Discrete   | RX0 / ~~RDMA~~                      | PASSED |
| deltacast_receiver      | IGX Thor | Discrete   | RX0 / RDMA (dma-buf, device memory) | PASSED |
| deltacast_receiver      | IGX Orin | Discrete   | RX0 / ~~RDMA~~                      | PASSED |
| deltacast_receiver      | IGX Orin | Discrete   | RX0 / RDMA (nv-p2p)                 | PASSED |
| deltacast_receiver      | IGX Orin | Discrete   | RX0 / RDMA (dma-buf, device memory) | PASSED |
| endoscopy_tool_tracking | IGX Thor | Integrated | RX0 / ~~RDMA~~                      | PASSED |
| endoscopy_tool_tracking | IGX Thor | Integrated | RX0 / RDMA (dma-buf, host memory)   | PASSED |
| endoscopy_tool_tracking | IGX Thor | Discrete   | RX0 / ~~RDMA~~                      | PASSED |
| endoscopy_tool_tracking | IGX Thor | Discrete   | RX0 / RDMA (dma-buf, device memory) | PASSED |

Earlier hardware validation, with the DELTACAST VideoMaster SDK `6.32` and Holoscan SDK 4.2. The minimum-required Holoscan SDK is now 4.6 (see [`metadata.json`](metadata.json)); the transmitter and receiver scenarios have been re-validated on 4.6 (see the table above), the `endoscopy_tool_tracking` scenarios only on IGX Thor and without overlay.

| Application             | Device                  | Configuration                       | Holoscan SDK 4.2 |
| ----------------------- | ----------------------- | ----------------------------------- | ---------------- |
| deltacast_transmitter   | DELTA-12G-elp-key 11    | TX0 (SDI) / ~~RDMA~~                | PASSED           |
| deltacast_transmitter   | DELTA-12G-elp-key 11    | TX0 (SDI) / RDMA                    | PASSED           |
| deltacast_receiver      | DELTA-12G-elp-key 11    | RX0 (SDI) / ~~RDMA~~                | PASSED           |
| deltacast_receiver      | DELTA-12G-elp-key 11    | RX0 (SDI) / RDMA                    | PASSED           |
| endoscopy_tool_tracking | DELTA-12G-elp-key 11    | RX0 (SDI) / ~~overlay~~ / ~~RDMA~~  | PASSED           |
| endoscopy_tool_tracking | DELTA-12G-elp-key 11    | RX0 (SDI) / ~~overlay~~ / RDMA      | PASSED           |
| endoscopy_tool_tracking | DELTA-12G-elp-key 11    | RX0/TX0 (SDI) / overlay / ~~RDMA~~  | PASSED           |
| endoscopy_tool_tracking | DELTA-12G-elp-key 11    | RX0/TX0 (SDI) / overlay / RDMA      | PASSED           |
