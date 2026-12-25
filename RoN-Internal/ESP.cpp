#include "ESP.hpp"
#include "Renderer.hpp"
#include "GameData.hpp"
#include "Config.hpp"
#include "Logger.hpp"

// Specific Entity Headers go here
#include "SDK/CyberneticsSuspect_V2_classes.hpp"
#include "SDK/CyberneticsSwat_V2_classes.hpp"
#include "SDK/Cybernetics_Civilian_V2_classes.hpp"
#include "SDK/ReadyOrNot_classes.hpp"

namespace ESP
{
    struct BoneLine {
        const wchar_t* Start;
        const wchar_t* End;
        SDK::FName StartName;
        SDK::FName EndName;
    };

    // Bones to connect with a line. The FNames get filled in on first use
    BoneLine SkeletonLines[] = {
        { L"Head", L"neck_1" },
        { L"neck_1", L"spine_3" },
        { L"spine_3", L"pelvis" },
        // Left arm
        { L"spine_3", L"clavicle_LE" },
        { L"clavicle_LE", L"upperarm_LE" },
        { L"upperarm_LE", L"lowerarm_LE" },
        { L"lowerarm_LE", L"hand_LE" },
        // Right arm
        { L"spine_3", L"clavicle_RI" },
        { L"clavicle_RI", L"upperarm_RI" },
        { L"upperarm_RI", L"lowerarm_RI" },
        { L"lowerarm_RI", L"hand_RI" },
        // Left leg
        { L"pelvis", L"thigh_LE" },
        { L"thigh_LE", L"calf_LE" },
        { L"calf_LE", L"foot_LE" },
        // Right leg
        { L"pelvis", L"thigh_RI" },
        { L"thigh_RI", L"calf_RI" },
        { L"calf_RI", L"foot_RI" },
    };

    SDK::FLinearColor GetColorFromType(EEntityType Type, EEntityStatus Status)
    {
        if (Status == EEntityStatus::Dead) return { 0.4f, 0.4f, 0.4f, 1.0f };
        if (Status == EEntityStatus::TrapDisabled) return { 0.4f, 0.4f, 0.4f, 1.0f };
        if (Status == EEntityStatus::Arrested) {
             Config::Color C = Config::Get().ESP.ColArrested;
             return { C.R, C.G, C.B, C.A };
        }

        Config::Color C = { 1.0f, 1.0f, 1.0f, 1.0f };
        switch (Type)
        {
            case EEntityType::Suspect: C = Config::Get().ESP.ColSuspect; break;
            case EEntityType::Civilian: C = Config::Get().ESP.ColCivilian; break;
            case EEntityType::Ally: C = Config::Get().ESP.ColAlly; break;
            case EEntityType::Trap: C = Config::Get().ESP.ColTrap; break;
            case EEntityType::Evidence: C = Config::Get().ESP.ColEvidence; break;
            case EEntityType::DroppedWeapon: C = Config::Get().ESP.ColDroppedWeapon; break;
            case EEntityType::Reportable: C = Config::Get().ESP.ColReportable; break;
        }
        return { C.R, C.G, C.B, C.A };
    }

    void DrawSkeleton(SDK::UCanvas* Canvas, SDK::APlayerController* PC, SDK::USkeletalMeshComponent* Mesh, SDK::FLinearColor Color)
    {
        if (!Mesh) return;

        // Bones stop moving when the character isn't rendered (behind walls), so force them to update
        Mesh->VisibilityBasedAnimTickOption = SDK::EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

        for (BoneLine& Line : SkeletonLines)
        {
            SDK::GetStaticName(Line.Start, Line.StartName);
            SDK::GetStaticName(Line.End, Line.EndName);
            if (!Mesh->DoesSocketExist(Line.StartName) || !Mesh->DoesSocketExist(Line.EndName)) continue;

            SDK::FVector StartPos = Mesh->GetSocketLocation(Line.StartName);
            SDK::FVector EndPos = Mesh->GetSocketLocation(Line.EndName);

            // Heads and limbs that get shot off can fly away from the body
            if (StartPos.GetDistanceTo(EndPos) > 75.0f) continue;

            SDK::FVector2D StartScreen, EndScreen;

            if (Renderer::WorldToScreen(PC, StartPos, StartScreen) && 
                Renderer::WorldToScreen(PC, EndPos, EndScreen))
            {
                Renderer::DrawLine(Canvas, StartScreen, EndScreen, Config::Get().ESP.SkeletonThickness, Color);
            }
        }
    }

    void DrawEntity(SDK::UCanvas* Canvas, SDK::APlayerController* PC, const CachedEntity& Entity)
    {
        if (!Entity.Actor) return;

        if (Config::Get().ESP.bSkeleton && Entity.Status != EEntityStatus::Dead)
        {
            if (Entity.Type == EEntityType::Suspect || Entity.Type == EEntityType::Civilian || Entity.Type == EEntityType::Ally)
            {
                SDK::ACharacter* Character = static_cast<SDK::ACharacter*>(Entity.Actor);
                DrawSkeleton(Canvas, PC, Character->Mesh, GetColorFromType(Entity.Type, Entity.Status));
            }
        }

        SDK::FVector Origin;

        // DroppedWeapon: use ItemMesh component location (actual physics-simulated position)
        // instead of Actor location (stale surrender/death position)
        if (Entity.Type == EEntityType::DroppedWeapon)
        {
            auto* Item = static_cast<SDK::ABaseItem*>(Entity.Actor);
            if (Item->ItemMesh)
            {
                Origin = Item->ItemMesh->K2_GetComponentLocation();
            }
            else
            {
                Origin = Entity.Actor->K2_GetActorLocation();
            }
        }
        else
        {
            Origin = Entity.Actor->K2_GetActorLocation();
        }
        
        // 2D Box Logic goes here. Not sure if there's a better way to do this
        float BoxHeightHalf = 90.0f;
        if (Entity.Type == EEntityType::Trap) BoxHeightHalf = 25.0f;
        if (Entity.Type == EEntityType::Evidence) BoxHeightHalf = 15.0f;
        if (Entity.Type == EEntityType::DroppedWeapon) BoxHeightHalf = 15.0f;
        if (Entity.Type == EEntityType::Reportable) BoxHeightHalf = 30.0f;

        SDK::FVector HeadPos = Origin; HeadPos.Z += BoxHeightHalf; 
        SDK::FVector FeetPos = Origin; FeetPos.Z -= BoxHeightHalf;

        SDK::FVector2D HeadScreen, FeetScreen;
        
        if (Renderer::WorldToScreen(PC, HeadPos, HeadScreen) && 
            Renderer::WorldToScreen(PC, FeetPos, FeetScreen))
        {
            float Height, Width, X, Y;

            Height = FeetScreen.Y - HeadScreen.Y;

            if (Entity.Type == EEntityType::Evidence || Entity.Type == EEntityType::DroppedWeapon || Entity.Type == EEntityType::Reportable)
            {
                Width = Height;
                X = HeadScreen.X - (Width);
                Y = HeadScreen.Y;
            }
            else
            {
                Width = Height * 0.5f;
                X = HeadScreen.X - (Width * 0.5f);
                Y = HeadScreen.Y;
            }

            SDK::FLinearColor Color = GetColorFromType(Entity.Type, Entity.Status);

            if (Config::Get().ESP.bBox)
            {
                Renderer::DrawBox(Canvas, { X, Y }, { Width, Height }, Config::Get().ESP.BoxThickness, Color);
            }
        }
    }

    void Draw(SDK::UCanvas* Canvas)
    {
        if (!Config::Get().ESP.bEnabled || !Canvas) return;

        SDK::UWorld* World = SDK::UWorld::GetWorld();
        if (!World || !World->OwningGameInstance || !World->OwningGameInstance->LocalPlayers[0]) return;
        SDK::APlayerController* PC = World->OwningGameInstance->LocalPlayers[0]->PlayerController;
        if (!PC) return;

        std::vector<CachedEntity> LocalList;
        
        GameData::DataMutex.lock();
        LocalList = GameData::CachedEntities;
        GameData::DataMutex.unlock();

        for (const CachedEntity& Ent : LocalList)
        {
            DrawEntity(Canvas, PC, Ent);
        }
    }
}
