#include <gtest/gtest.h>

#include "World/ECS/Registry.h"

using namespace Lumina;

namespace
{
    struct FViewGrowthDriver
    {
        int32 Value = 0;
    };

    struct FViewGrowthSecond
    {
        int32 Value = 0;
    };

    struct FViewGrowthExcluded {};
    struct FViewGrowthRequired {};

    struct FPageSplitEntities
    {
        ECS::FEntity Seed;
        ECS::FEntity Target;
        ECS::FEntity Trigger;
    };

    // Places Seed on sparse page 0 and Target/Trigger on page 1 so emplacing on Target grows SparsePages without freeing in-place.
    FPageSplitEntities CreatePageSplitEntities(ECS::FRegistry& Registry)
    {
        FPageSplitEntities Result;
        Result.Seed = Registry.Create();
        while (true)
        {
            const ECS::FEntity Entity = Registry.Create();
            if (Entity.GetIndex() == ECS::FSparseSet::SparsePageSize)
            {
                Result.Target = Entity;
                break;
            }
        }
        Result.Trigger = Registry.Create();
        return Result;
    }

    template<typename... TComponents>
    void EmplaceAll(ECS::FRegistry& Registry, ECS::FEntity Entity)
    {
        (Registry.Emplace<TComponents>(Entity), ...);
    }
}

TEST(ECSViewFilterGrowth, RangeForIteratorRefreshesExcludeProbeOnPageGrowth)
{
    ECS::FRegistry Registry;
    const FPageSplitEntities Entities = CreatePageSplitEntities(Registry);
    Registry.Emplace<FViewGrowthExcluded>(Entities.Seed);
    Registry.Emplace<FViewGrowthDriver>(Entities.Target);
    Registry.Emplace<FViewGrowthDriver>(Entities.Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    for (ECS::FEntity Entity : Registry.View<FViewGrowthDriver>(ECS::TExclude<FViewGrowthExcluded>{}))
    {
        if (Entity == Entities.Trigger)
        {
            bVisitedTrigger = true;
            Registry.Emplace<FViewGrowthExcluded>(Entities.Target);
        }
        else if (Entity == Entities.Target)
        {
            bVisitedTarget = true;
        }
    }

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, EachIteratorRefreshesExcludeProbeOnPageGrowth)
{
    ECS::FRegistry Registry;
    const FPageSplitEntities Entities = CreatePageSplitEntities(Registry);
    Registry.Emplace<FViewGrowthExcluded>(Entities.Seed);
    Registry.Emplace<FViewGrowthDriver>(Entities.Target);
    Registry.Emplace<FViewGrowthDriver>(Entities.Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    for (auto [Entity, Driver] : Registry.View<FViewGrowthDriver>(ECS::TExclude<FViewGrowthExcluded>{}).Each())
    {
        (void)Driver;
        if (Entity == Entities.Trigger)
        {
            bVisitedTrigger = true;
            Registry.Emplace<FViewGrowthExcluded>(Entities.Target);
        }
        else if (Entity == Entities.Target)
        {
            bVisitedTarget = true;
        }
    }

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, ForEachDirectScanRefreshesExcludeProbeOnPageGrowth)
{
    ECS::FRegistry Registry;
    const FPageSplitEntities Entities = CreatePageSplitEntities(Registry);
    Registry.Emplace<FViewGrowthExcluded>(Entities.Seed);
    Registry.Emplace<FViewGrowthDriver>(Entities.Target);
    Registry.Emplace<FViewGrowthDriver>(Entities.Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    Registry.View<const FViewGrowthDriver>(ECS::TExclude<FViewGrowthExcluded>{}).ForEach(
        [&](ECS::FEntity Entity, const FViewGrowthDriver&)
        {
            if (Entity == Entities.Trigger)
            {
                bVisitedTrigger = true;
                Registry.Emplace<FViewGrowthExcluded>(Entities.Target);
            }
            else if (Entity == Entities.Target)
            {
                bVisitedTarget = true;
            }
        });

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, ForEachDirectScanObservesExcludeAddedToEmptyPool)
{
    ECS::FRegistry Registry;
    const ECS::FEntity Target = Registry.Create();
    const ECS::FEntity Trigger = Registry.Create();
    Registry.Emplace<FViewGrowthDriver>(Target);
    Registry.Emplace<FViewGrowthDriver>(Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    Registry.View<const FViewGrowthDriver>(ECS::TExclude<FViewGrowthExcluded>{}).ForEach(
        [&](ECS::FEntity Entity, const FViewGrowthDriver&)
        {
            if (Entity == Trigger)
            {
                bVisitedTrigger = true;
                Registry.Emplace<FViewGrowthExcluded>(Target);
            }
            else if (Entity == Target)
            {
                bVisitedTarget = true;
            }
        });

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, ForEachInRangeObservesExcludeAddedToEmptyPool)
{
    ECS::FRegistry Registry;
    const ECS::FEntity Target = Registry.Create();
    const ECS::FEntity Trigger = Registry.Create();
    EmplaceAll<FViewGrowthDriver, FViewGrowthSecond>(Registry, Target);
    EmplaceAll<FViewGrowthDriver, FViewGrowthSecond>(Registry, Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    Registry.View<FViewGrowthDriver, FViewGrowthSecond>(ECS::TExclude<FViewGrowthExcluded>{}).ForEach(
        [&](ECS::FEntity Entity, FViewGrowthDriver&, FViewGrowthSecond&)
        {
            if (Entity == Trigger)
            {
                bVisitedTrigger = true;
                Registry.Emplace<FViewGrowthExcluded>(Target);
            }
            else if (Entity == Target)
            {
                bVisitedTarget = true;
            }
        });

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, ForEachInRangeObservesExcludeAddedToPreviouslyClearedPool)
{
    ECS::FRegistry Registry;
    const ECS::FEntity Seed = Registry.Create();
    Registry.Emplace<FViewGrowthExcluded>(Seed);
    // Leaves Num() == 0 with PageCount == 1 so a later page-0 emplace does not bump LayoutGeneration.
    Registry.Remove<FViewGrowthExcluded>(Seed);

    const ECS::FEntity Target = Registry.Create();
    const ECS::FEntity Trigger = Registry.Create();
    EmplaceAll<FViewGrowthDriver, FViewGrowthSecond>(Registry, Target);
    EmplaceAll<FViewGrowthDriver, FViewGrowthSecond>(Registry, Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    Registry.View<FViewGrowthDriver, FViewGrowthSecond>(ECS::TExclude<FViewGrowthExcluded>{}).ForEach(
        [&](ECS::FEntity Entity, FViewGrowthDriver&, FViewGrowthSecond&)
        {
            if (Entity == Trigger)
            {
                bVisitedTrigger = true;
                Registry.Emplace<FViewGrowthExcluded>(Target);
            }
            else if (Entity == Target)
            {
                bVisitedTarget = true;
            }
        });

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, ForEachEntityRefreshesExcludeProbeOnPageGrowth)
{
    ECS::FRegistry Registry;
    const FPageSplitEntities Entities = CreatePageSplitEntities(Registry);
    Registry.Emplace<FViewGrowthExcluded>(Entities.Seed);
    Registry.Emplace<FViewGrowthDriver>(Entities.Target);
    Registry.Emplace<FViewGrowthDriver>(Entities.Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    Registry.View<FViewGrowthDriver>(ECS::TExclude<FViewGrowthExcluded>{}).ForEachEntity(
        [&](ECS::FEntity Entity)
        {
            if (Entity == Entities.Trigger)
            {
                bVisitedTrigger = true;
                Registry.Emplace<FViewGrowthExcluded>(Entities.Target);
            }
            else if (Entity == Entities.Target)
            {
                bVisitedTarget = true;
            }
        });

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, ForEachEntityObservesExcludeAddedToEmptyPool)
{
    ECS::FRegistry Registry;
    const ECS::FEntity Target = Registry.Create();
    const ECS::FEntity Trigger = Registry.Create();
    Registry.Emplace<FViewGrowthDriver>(Target);
    Registry.Emplace<FViewGrowthDriver>(Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    Registry.View<FViewGrowthDriver>(ECS::TExclude<FViewGrowthExcluded>{}).ForEachEntity(
        [&](ECS::FEntity Entity)
        {
            if (Entity == Trigger)
            {
                bVisitedTrigger = true;
                Registry.Emplace<FViewGrowthExcluded>(Target);
            }
            else if (Entity == Target)
            {
                bVisitedTarget = true;
            }
        });

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, ForEachGroupedRangeRefreshesExcludeProbeOnPageGrowth)
{
    ECS::FRegistry Registry;
    ASSERT_NE((Registry.DeclareGroup<FViewGrowthDriver, FViewGrowthSecond>()), nullptr);

    const FPageSplitEntities Entities = CreatePageSplitEntities(Registry);
    Registry.Emplace<FViewGrowthExcluded>(Entities.Seed);
    EmplaceAll<FViewGrowthDriver, FViewGrowthSecond>(Registry, Entities.Target);
    EmplaceAll<FViewGrowthDriver, FViewGrowthSecond>(Registry, Entities.Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    Registry.View<FViewGrowthDriver, FViewGrowthSecond>(ECS::TExclude<FViewGrowthExcluded>{}).ForEach(
        [&](ECS::FEntity Entity, FViewGrowthDriver&, FViewGrowthSecond&)
        {
            if (Entity == Entities.Trigger)
            {
                bVisitedTrigger = true;
                Registry.Emplace<FViewGrowthExcluded>(Entities.Target);
            }
            else if (Entity == Entities.Target)
            {
                bVisitedTarget = true;
            }
        });

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, ForEachGroupedRangeObservesExcludeAddedToEmptyPool)
{
    ECS::FRegistry Registry;
    ASSERT_NE((Registry.DeclareGroup<FViewGrowthDriver, FViewGrowthSecond>()), nullptr);

    const ECS::FEntity Target = Registry.Create();
    const ECS::FEntity Trigger = Registry.Create();
    EmplaceAll<FViewGrowthDriver, FViewGrowthSecond>(Registry, Target);
    EmplaceAll<FViewGrowthDriver, FViewGrowthSecond>(Registry, Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    Registry.View<FViewGrowthDriver, FViewGrowthSecond>(ECS::TExclude<FViewGrowthExcluded>{}).ForEach(
        [&](ECS::FEntity Entity, FViewGrowthDriver&, FViewGrowthSecond&)
        {
            if (Entity == Trigger)
            {
                bVisitedTrigger = true;
                Registry.Emplace<FViewGrowthExcluded>(Target);
            }
            else if (Entity == Target)
            {
                bVisitedTarget = true;
            }
        });

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, ForEachEntityGroupedRefreshesExcludeProbeOnPageGrowth)
{
    ECS::FRegistry Registry;
    ASSERT_NE((Registry.DeclareGroup<FViewGrowthDriver, FViewGrowthSecond>()), nullptr);

    const FPageSplitEntities Entities = CreatePageSplitEntities(Registry);
    Registry.Emplace<FViewGrowthExcluded>(Entities.Seed);
    EmplaceAll<FViewGrowthDriver, FViewGrowthSecond>(Registry, Entities.Target);
    EmplaceAll<FViewGrowthDriver, FViewGrowthSecond>(Registry, Entities.Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    Registry.View<FViewGrowthDriver, FViewGrowthSecond>(ECS::TExclude<FViewGrowthExcluded>{}).ForEachEntity(
        [&](ECS::FEntity Entity)
        {
            if (Entity == Entities.Trigger)
            {
                bVisitedTrigger = true;
                Registry.Emplace<FViewGrowthExcluded>(Entities.Target);
            }
            else if (Entity == Entities.Target)
            {
                bVisitedTarget = true;
            }
        });

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_FALSE(bVisitedTarget);
}

TEST(ECSViewFilterGrowth, RangeForIteratorRefreshesWithProbeOnPageGrowth)
{
    ECS::FRegistry Registry;
    (void)Registry.Create();
    const ECS::FEntity Trigger = Registry.Create();
    ECS::FEntity Target = ECS::NullEntity;
    while (true)
    {
        const ECS::FEntity Entity = Registry.Create();
        if (Entity.GetIndex() == ECS::FSparseSet::SparsePageSize)
        {
            Target = Entity;
            break;
        }
    }

    // Target sits at dense slot 0 so backwards iteration visits Trigger (page 0) before Target (page 1).
    Registry.Emplace<FViewGrowthDriver>(Target);
    Registry.Emplace<FViewGrowthDriver>(Trigger);
    Registry.Emplace<FViewGrowthRequired>(Trigger);

    bool bVisitedTrigger = false;
    bool bVisitedTarget = false;
    for (ECS::FEntity Entity : Registry.View<FViewGrowthDriver, ECS::With<FViewGrowthRequired>>())
    {
        if (Entity == Trigger)
        {
            bVisitedTrigger = true;
            Registry.Emplace<FViewGrowthRequired>(Target);
        }
        else if (Entity == Target)
        {
            bVisitedTarget = true;
        }
    }

    EXPECT_TRUE(bVisitedTrigger);
    EXPECT_TRUE(bVisitedTarget);
}
