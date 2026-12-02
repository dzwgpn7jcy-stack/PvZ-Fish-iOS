/*
 * 大肥鱼植物大战僵尸 - Mod 逻辑（重写实现）
 * 纯新增文件，不改第三方原有文件之外的行为。
 */
#ifndef PVZP_FISHMOD_H
#define PVZP_FISHMOD_H

#include <string>
#include "../ConstEnums.h"

namespace Sexy { class Graphics; }

class Plant;
class Board;

namespace FishMod
{
bool        IsModSeed(SeedType theSeedType);
bool        IsFishPlant(SeedType theSeedType);
bool        IsRiceSeed(SeedType theSeedType);
bool        IsRiceCooker(SeedType theSeedType);
std::string GetName(SeedType theSeedType);
std::string GetToolTip(SeedType theSeedType);
int         GetHealth(SeedType theSeedType);
int         GetCost(SeedType theSeedType);
int         GetRefreshTime(SeedType theSeedType);
int         GetSubclass(SeedType theSeedType);

void        PlantInit(Plant* thePlant);
void        Update(Plant* thePlant);
void        Draw(Plant* thePlant, Sexy::Graphics* g);
void        DrawSeedIcon(Sexy::Graphics* g, SeedType theSeedType, float thePosX, float thePosY);

// 白饭被种到鱼身上：给该鱼上 buff
void        OnRicePlanted(Plant* theTargetPlant);

// 资源：鲸元与大白饭
void        AddYuan(Board* theBoard, int theAmount);
bool        SpendYuan(Board* theBoard, int theAmount);
void        AddRice(Board* theBoard, int theAmount);
bool        TryUseRice(Board* theBoard);

// 屏幕 HUD：鲸元 / 白饭 / 商店按钮 / Q弹曲名
void        DrawHUD(Board* theBoard, Sexy::Graphics* g);

// 鼠标：商店面板与 Q弹鱼点歌（返回 true 表示这次点击已被 Mod 吃掉）
bool        MouseDown(Board* theBoard, int x, int y, int theClickCount);

// 每帧一次的 Mod 级更新（背景音乐、存档等）
void        TickBoard(Board* theBoard);

// 从存档读回鲸元总数（Board::InitLevel 调用）
void        LoadProfile(Board* theBoard);

// 新关开始时清空场上 Token（Board::InitLevel 调用）
void        ResetTokens();

// 种子栏补充大肥鱼卡片（Board::Update 每帧调用，内部只生效一次）
void        StockFishCards(Board* theBoard);

// 花 50 鲸元再要一张鱼卡（HUD 的「鱼卡」按钮）
bool        GiveFishCard(Board* theBoard);
}  // namespace FishMod

#endif  // PVZP_FISHMOD_H
