#include "RHITestHarness.h"
#include "Log/Log.h"

namespace Lumina::RHITests
{
    // Gated behind a graphics value no one has submitted yet, so the work stays pending until the test releases it.
    RHI_TEST(BackgroundQueue, PendingWorkDoesNotHoldTheFrame)
    {
        // Sharing graphics would put the releasing submit behind the gate on one queue.
        if (!RHI::SupportsAsyncCompute())
        {
            LOG_INFO("(background shares the graphics queue on this device -- nothing to exercise)");
            return;
        }

        const RHI::FGPUAllocation Buffer = Ctx.Malloc(256, RHI::EMemoryType::GPUOnly, "RHITests.BackgroundGate");
        RHI_REQUIRE(Buffer.Gpu != 0);

        RHI::WaitDeviceIdle();
        const RHI::FSemaphoreH GraphicsTimeline = RHI::GetQueueTimeline(RHI::EQueueType::Graphics);
        const RHI::FSemaphoreH BackgroundTimeline = RHI::GetQueueTimeline(RHI::EQueueType::Background);
        const RHI::FSemaphoreInfo Gate{ GraphicsTimeline, RHI::GetSemaphoreValue(GraphicsTimeline) + 1 };

        const RHI::FCmdListH Gated = RHI::OpenCommandList(RHI::EQueueType::Background);
        RHI::CmdMemzero(Gated, { Buffer.Gpu, 256 });
        const uint64 GatedValue = RHI::Submit(RHI::EQueueType::Background, TSpan{ &Gated, 1 }, TSpan{ &Gate, 1 });

        // A frame slot waiting on Background would never return here.
        Ctx.PumpFrames(RHI::kFramesInFlight * 2);
        RHI_CHECK(RHI::GetSemaphoreValue(BackgroundTimeline) < GatedValue);

        const RHI::FCmdListH WhilePending = RHI::OpenCommandList(RHI::EQueueType::Background);
        RHI_CHECK(WhilePending != Gated);
        RHI::ResetCommandList(WhilePending);

        Ctx.SubmitAndWait(Ctx.OpenCL());
        RHI::WaitSemaphore(BackgroundTimeline, GatedValue);
    }

    RHI_TEST(BackgroundQueue, ListRecyclesOnceItsValueSignals)
    {
        const RHI::FGPUAllocation Buffer = Ctx.Malloc(256, RHI::EMemoryType::GPUOnly, "RHITests.BackgroundRecycle");
        RHI_REQUIRE(Buffer.Gpu != 0);

        const RHI::FCmdListH List = RHI::OpenCommandList(RHI::EQueueType::Background);
        RHI::CmdMemzero(List, { Buffer.Gpu, 256 });
        const uint64 Value = RHI::Submit(RHI::EQueueType::Background, TSpan{ &List, 1 });
        RHI::WaitSemaphore(RHI::GetQueueTimeline(RHI::EQueueType::Background), Value);

        Ctx.PumpFrames(1);
        RHI_CHECK_EQ(RHI::GetOpenCommandListCount(RHI::EQueueType::Background), 0u);

        const RHI::FCmdListH Reopened = RHI::OpenCommandList(RHI::EQueueType::Background);
        RHI_CHECK(Reopened == List);
        RHI::ResetCommandList(Reopened);
    }

    // Runs on whatever queue Background resolves to, so a device that aliases it covers the shared paths.
    RHI_TEST(BackgroundQueue, SubmitsAlongsideTheOtherQueues)
    {
        LOG_INFO("Background queue: {}", RHI::SupportsBackgroundQueue() ? "dedicated" : "shared");

        constexpr uint64 Bytes = 256;
        const RHI::FGPUAllocation Readback =
            Ctx.Malloc(Bytes, RHI::EMemoryType::CPURead, "RHITests.BackgroundReadback");
        const RHI::FGPUAllocation Scratch = Ctx.Malloc(Bytes, RHI::EMemoryType::GPUOnly, "RHITests.BackgroundScratch");
        RHI_REQUIRE(Readback.Gpu != 0 && Scratch.Gpu != 0);

        const RHI::FSemaphoreH BackgroundTimeline = RHI::GetQueueTimeline(RHI::EQueueType::Background);
        uint64 LastBackgroundValue = 0;
        for (uint32 Round = 1; Round <= 4; ++Round)
        {
            const RHI::FCmdListH ComputeList = RHI::OpenCommandList(RHI::EQueueType::Compute);
            RHI::CmdMemzero(ComputeList, { Scratch.Gpu, Bytes });
            RHI::Submit(RHI::EQueueType::Compute, TSpan{ &ComputeList, 1 });

            const RHI::FCmdListH BackgroundList = RHI::OpenCommandList(RHI::EQueueType::Background);
            RHI::CmdMemset(BackgroundList, { Readback.Gpu, Bytes }, Round);
            RHI::CmdBarrier(BackgroundList,
                RHI::EStageFlags::Transfer, RHI::EAccessFlags::TransferWrite,
                RHI::EStageFlags::Host, RHI::EAccessFlags::HostRead);
            const uint64 BackgroundValue = RHI::Submit(RHI::EQueueType::Background, TSpan{ &BackgroundList, 1 });
            RHI_CHECK(BackgroundValue > LastBackgroundValue);
            LastBackgroundValue = BackgroundValue;

            Ctx.SubmitAndWait(Ctx.OpenCL());
            RHI::WaitSemaphore(BackgroundTimeline, BackgroundValue);
            RHI_CHECK_EQ(*Readback.CpuAs<const uint32>(), Round);
            Ctx.PumpFrames(1);
        }
        RHI::WaitDeviceIdle();
    }
}
