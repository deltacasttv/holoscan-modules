# Deltacast Videomaster Receiver

This application demonstrates the use of `videomaster_source` to receive and display video streams from a Deltacast capture card using Holoviz for visualization.

## Requirements

Install the DELTACAST VideoMaster SDK and driver and contact [DELTACAST.TV](https://www.deltacast.tv/) (or `support@deltacast.tv`) for SDK access. Then build with the real SDK linked in — see Build Instructions below.

A mock library is provided for testing purposes in the event that a capture card is not available.

## Configuration

The `deltacast` section of `deltacast_receiver.yaml` sets the operator parameters. `rdma` enables
GPUDirect RDMA, `rdma_type` selects its path and `dev_id` the CUDA device; see
[GPUDirect RDMA](../../operators/deltacast_videomaster/README.md#gpudirect-rdma) for the requirements of
each path and the GPU selection on IGX Thor. The width, height, progressive and framerate values must
match the input signal.

## Build and Run Instructions

See [Building from Source](../../README.md#building-from-source) in the top-level README. To link against the real VideoMaster SDK (in place of the bundled mock):

```bash
holoscan build deltacast_receiver --language cpp --local \
    --configure-args="-DVIDEOMASTER_USE_MOCK=OFF -DVIDEOMASTER_SDK_DIR=<path to VideoMaster SDK>"
```

`VIDEOMASTER_SDK_DIR` is optional. Use it only when the SDK is installed in a non-default location. For the full SDK detection order and examples, see the top-level [DELTACAST.TV VideoMaster SDK](../../README.md#deltacasttv-videomaster-sdk) section.

Once built, run from the repository root (`build/` is the CMake build directory):

```bash
# C++
./build/applications/deltacast_receiver/cpp/deltacast_receiver

# Python (bindings are staged in build/python/lib)
PYTHONPATH=build/python/lib${PYTHONPATH:+:$PYTHONPATH} \
  python3 applications/deltacast_receiver/python/deltacast_receiver.py
```
