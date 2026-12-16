/* SPDX-FileCopyrightText: Copyright (c) 2026 Deltacast / NVIDIA. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 *
 * Mock VideoMasterHD Application Buffers header.
 * Declarations only — see mock_sdk.cpp for implementations.
 */
#pragma once

#include "VideoMasterHD_Core.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ── Application buffer descriptor ──────────────────────────────────────── */
/* Mirrors the VideoMaster SDK 6.39 layout: Type shares its storage with the
 * legacy RDMAEnabled member, and Descriptor is only read for dma-buf buffers. */
typedef enum _VHD_APPLICATION_BUFFER_DESCRIPTOR_TYPE {
    VHD_APPLICATION_BUFFER_DESCRIPTOR_TYPE_HOST = 0,        /* same as FALSE */
    VHD_APPLICATION_BUFFER_DESCRIPTOR_TYPE_NVIDIA_P2P = 1,  /* same as TRUE  */
    VHD_APPLICATION_BUFFER_DESCRIPTOR_TYPE_DMABUF = 2,      /* Linux only    */
    NB_VHD_APPLICATION_BUFFER_DESCRIPTOR_TYPES
} VHD_APPLICATION_BUFFER_DESCRIPTOR_TYPE;

typedef struct _VHD_DMABUF_DESCRIPTOR {
    LONG Fd;            /* dma-buf file descriptor, owned by the application */
} VHD_DMABUF_DESCRIPTOR;

typedef struct _VHD_APPLICATION_BUFFER_DESCRIPTOR {
    ULONG  Size;        /* sizeof this struct */
    UBYTE* pBuffer;     /* caller-allocated buffer (application view) */
    union {
        BOOL32 RDMAEnabled;                           /* legacy name of Type */
        VHD_APPLICATION_BUFFER_DESCRIPTOR_TYPE Type;
    };
    void*  pUserContext;
    union {
        VHD_DMABUF_DESCRIPTOR DmaBuf;  /* valid when Type is ..._TYPE_DMABUF */
    } Descriptor;
} VHD_APPLICATION_BUFFER_DESCRIPTOR;

/* ── Function declarations ───────────────────────────────────────────────── */
ULONG VHD_InitApplicationBuffers(HANDLE StreamHandle);

ULONG VHD_GetApplicationBuffersSize(HANDLE StreamHandle, int BufferType,
                                    ULONG* pSize);

ULONG VHD_CreateSlotEx(HANDLE StreamHandle,
                       VHD_APPLICATION_BUFFER_DESCRIPTOR* pDescriptors,
                       HANDLE* pSlotHandle);

ULONG VHD_GetSlotBuffer(HANDLE SlotHandle, ULONG BufferType,
                        BYTE** ppBuffer, ULONG* pSize);

ULONG VHD_QueueInSlot(HANDLE SlotHandle);
ULONG VHD_QueueOutSlot(HANDLE SlotHandle);

ULONG VHD_WaitSlotFilled(HANDLE StreamHandle, HANDLE* pSlotHandle,
                         ULONG TimeoutMs);
ULONG VHD_WaitSlotSent(HANDLE StreamHandle, HANDLE* pSlotHandle,
                       ULONG TimeoutMs);

#ifdef __cplusplus
}
#endif
