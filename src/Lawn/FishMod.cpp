/*
 * 大肥鱼植物大战僵尸 - Mod 逻辑（重写实现）
 */
#include "FishMod.h"

#include "Board.h"
#include "Plant.h"
#include "SeedPacket.h"
#include "Zombie.h"
#include "../LawnApp.h"
#include "../ConstEnums.h"
#include "../PvzpLib/PvzpCommon.h"
#include "../SexyAppFramework/graphics/Graphics.h"
#include "../SexyAppFramework/graphics/Image.h"
#include "../SexyAppFramework/graphics/SharedImage.h"
#include "../SexyAppFramework/paklib/PakInterface.h"
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <format>
#include <string>

// ---------------------------------------------------------------------------
// debug log: fishmod.log in the working directory
// ---------------------------------------------------------------------------
static FILE* sFishLog = nullptr;

static void FishLog(const char* theFormat, ...)
{
	if (sFishLog == nullptr)
	{
		sFishLog = fopen("fishmod.log", "w");
		if (sFishLog == nullptr)
		{
			return;
		}
	}

	va_list anArgs;
	va_start(anArgs, theFormat);
	vfprintf(sFishLog, theFormat, anArgs);
	va_end(anArgs);
	fputc('\n', sFishLog);
	fflush(sFishLog);
}

namespace FishMod
{
namespace
{

struct FrameSeq
{
	const char*		theDir;
	const char*		thePrefix;
	int32_t			theDigits;
	int32_t			theCount;
	int32_t			theTicksPerFrame;
	bool			theLoop;
};

struct ModSeedDesc
{
	const FrameSeq*	theSeqs;
	int32_t			theSeqCount;
	int32_t			theHealth;
	int32_t			theCost;
	int32_t			theRefreshTime;
	int32_t			theSubclass;
	const char*		theName;
	const char*		theToolTip;
};

static const FrameSeq cBluefishSeqs[] = {
	{ "images/bluefish", "idle_", 2, 49, 8, true },
	{ "images/bluefish", "attack_", 3, 241, 6, false },
};

static const FrameSeq cGunfishSeqs[] = {
	{ "images/gunfish", "prepare_", 3, 121, 6, true },
	{ "images/gunfish", "attack_", 3, 97, 6, true },
	{ "images/gunfish", "aim_", 3, 50, 6, true },
	{ "images/gunfish", "moyu_", 3, 97, 8, true },
};

static const FrameSeq cTokenfishSeqs[] = {
	{ "images/tokenfish", "idle_", 3, 97, 6, true },
	{ "images/tokenfish", "attack_", 3, 97, 6, true },
};

static const FrameSeq cQtanfishSeqs[] = {
	{ "images/qtanfish", "qtan_", 4, 105, 7, true },
};

static const FrameSeq cGptfishSeqs[] = {
	{ "images/gptfish", "gpt_idle_", 4, 97, 7, true },
	{ "images/gptfish", "gpt_paint_", 4, 78, 7, true },
	{ "images/gptfish", "gpt_qidle_", 4, 97, 7, true },
	{ "images/gptfish", "gpt_qpaint_", 4, 66, 7, true },
};

static const FrameSeq cEatriceSeqs[] = {
	{ "images/eatrice", "idle_", 4, 97, 7, true },
	{ "images/eatrice", "eat_", 4, 204, 6, true },
};

static const FrameSeq cUsersunflowerSeqs[] = {
	{ "images/usersunflower", "idle_", 4, 194, 7, true },
	{ "images/usersunflower", "wave_", 4, 194, 7, true },
};

static const FrameSeq cClaudeSeqs[] = {
	{ "images/claude", "claude_", 4, 116, 7, true },
};

static const FrameSeq cRicecookerSeqs[] = {
	{ "images/bigrice", "cook_", 4, 97, 7, true },
	{ "images/bigrice", "done_", 4, 97, 7, true },
};

#define FISH_SEQ_COUNT(ARR) static_cast<int32_t>(sizeof(ARR) / sizeof((ARR)[0]))

static const ModSeedDesc cSeeds[] = {
	{ cBluefishSeqs, FISH_SEQ_COUNT(cBluefishSeqs), 300, 100, 750, 0, "\xe8\x93\x9d\xe8\x89\xb2\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc", "\xe6\x88\xb4\xe9\x92\xa2\xe7\x9b\x86\xef\xbc\x8c\xe7\xa0\xb8\xe5\x83\xb5\xe5\xb0\xb8" },
	{ cGunfishSeqs, FISH_SEQ_COUNT(cGunfishSeqs), 300, 200, 750, 0, "\xe6\x89\x93\xe6\x9e\xaa\xe8\x93\x9d\xe8\x89\xb2\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc", "\xe5\xb0\x84\xe5\x87\xba\xe8\x83\xbd\xe5\x87\xbb\xe9\x80\x80\xe7\x9a\x84\xe5\xad\x90\xe5\xbc\xb9" },
	{ cTokenfishSeqs, FISH_SEQ_COUNT(cTokenfishSeqs), 300, 50, 750, 0, "token\xe6\x9d\xa5", "\xe6\x8e\xa0\xe5\xa4\xba\xe5\x83\xb5\xe5\xb0\xb8\xe7\x9a\x84token" },
	{ cQtanfishSeqs, FISH_SEQ_COUNT(cQtanfishSeqs), 300, 175, 750, 0, "Q\xe5\xbc\xb9\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc", "\xe5\x94\xaf\xe4\xb8\x80\xe6\xad\x8c\xe5\xa7\xac" },
	{ cGptfishSeqs, FISH_SEQ_COUNT(cGptfishSeqs), 300, 150, 750, 0, "\xe8\x82\xa5\xe9\xb1\xbc\xe7\x94\xbb\xe5\xb8\x88", "\xe7\x94\xbb\xe5\x87\xba\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc\xe5\x8d\xa1\xe7\x89\x8c" },
	{ cEatriceSeqs, FISH_SEQ_COUNT(cEatriceSeqs), 300, 175, 750, 0, "\xe5\xb9\xb2\xe9\xa5\xad\xe9\xb1\xbc", "\xe4\xbf\x9d\xe6\x8a\xa4\xe9\x98\xb3\xe5\x85\x89\xe8\xb5\x9a\xe7\xa1\xac\xe5\xb8\x81" },
	{ cUsersunflowerSeqs, FISH_SEQ_COUNT(cUsersunflowerSeqs), 300, 50, 750, 0, "\xe7\x94\xa8\xe6\x88\xb7\xe4\xb8\x8e\xe5\x90\x91\xe6\x97\xa5\xe8\x91\xb5", "\xe4\xb8\x80\xe8\xb5\xb7\xe7\x94\x9f\xe4\xba\xa7\xe9\x98\xb3\xe5\x85\x89\xe5\x92\x8c\xe7\xa1\xac\xe5\xb8\x81" },
	{ cClaudeSeqs, FISH_SEQ_COUNT(cClaudeSeqs), 300, 350, 750, 0, "\xe5\xa4\xa7\xe5\xb0\x8f\xe5\xa7\x90", "\xe5\x8e\x8b\xe6\xa6\xa8\xe7\x94\xa8\xe6\x88\xb7\xe5\x86\x8d\xe8\xb8\xa2\xe9\xa3\x9e" },
	{ cRicecookerSeqs, FISH_SEQ_COUNT(cRicecookerSeqs), 300, 100, 750, 0, "\xe7\x94\xb5\xe9\xa5\xad\xe7\x85\xb2", "\xe4\xba\xa7\xe5\x87\xba\xe7\x99\xbd\xe9\xa5\xad\xef\xbc\x8c\xe5\x96\x82\xe7\xbb\x99\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc" },
	{ nullptr, 0, 300, 25, 750, 0, "\xe7\x99\xbd\xe9\xa5\xad", "\xe7\xa7\x8d\xe5\x88\xb0\xe5\xa4\xa7\xe8\x82\xa5\xe9\xb1\xbc\xe8\xba\xab\xe4\xb8\x8a\xef\xbc\x8c\xe5\x96\x82\xe5\xae\x83\xe5\x90\x83\xe9\xa5\xad" },
};

static constexpr int32_t cSeedCount = static_cast<int32_t>(sizeof(cSeeds) / sizeof(cSeeds[0]));
static constexpr int32_t cMaxStates = 4;
static constexpr int32_t cMaxFrames = 256;

struct FrameCache
{
	SharedImageRef	theFrames[cMaxStates][cMaxFrames];
	bool	theLoaded[cMaxStates];
};

static FrameCache sFrameCache[cSeedCount]{};

static int32_t SeedIndex(SeedType theSeedType)
{
	return static_cast<int32_t>(theSeedType) - static_cast<int32_t>(SeedType::SEED_BLUEFISH);
}

static bool ValidIndex(int32_t theIndex)
{
	return theIndex >= 0 && theIndex < cSeedCount;
}

static const ModSeedDesc& DescOf(int32_t theIndex)
{
	return cSeeds[theIndex];
}

static const FrameSeq* SeqOf(int32_t theIndex, int32_t theState, int32_t* theCount)
{
	const ModSeedDesc& aDesc = DescOf(theIndex);
	if (theState < 0 || theState >= aDesc.theSeqCount || aDesc.theSeqs == nullptr)
	{
		*theCount = 0;
		return nullptr;
	}
	*theCount = aDesc.theSeqs[theState].theCount;
	return &aDesc.theSeqs[theState];
}

static Image* LoadFrame(SeedType theSeedType, int32_t theState, int32_t theFrame)
{
	int32_t aIndex = SeedIndex(theSeedType);
	if (!ValidIndex(aIndex) || theState < 0 || theState >= cMaxStates)
	{
		return nullptr;
	}

	FrameCache& aCache = sFrameCache[aIndex];
	if (!aCache.theLoaded[theState])
	{
		int32_t aCount = 0;
		const FrameSeq* aSeq = SeqOf(aIndex, theState, &aCount);
		if (aSeq != nullptr)
		{
			for (int32_t i = 0; i < aCount && i < cMaxFrames; i++)
			{
				std::string aPath = std::format("{}/{}{:0{}}.png", aSeq->theDir, aSeq->thePrefix, i, aSeq->theDigits);
				if (gPakInterface == nullptr || gSexyAppBase == nullptr || !gPakInterface->Contains(aPath))
				{
					FishLog("[miss] %s", aPath.c_str());
					continue;
				}

				bool aIsNew = false;
				// Keep the SharedImageRef: a bare Image* lets the refcount drop to zero and
				// CleanSharedImages then frees the texture, so later use is a wild pointer
				// (this was the 0xc0000005 crash).
				aCache.theFrames[theState][i] = gSexyAppBase->GetSharedImage(aPath, "", &aIsNew);
			}
		}
		aCache.theLoaded[theState] = true;
	}

	if (theFrame < 0 || theFrame >= cMaxFrames)
	{
		return nullptr;
	}
	return aCache.theFrames[theState][theFrame];
}

static Image* CurrentFrame(Plant* thePlant)
{
	int32_t aState = thePlant->mFishState;
	int32_t aFrame = thePlant->mFishFrame;
	int32_t aCount = 0;
	if (SeqOf(SeedIndex(thePlant->mSeedType), aState, &aCount) == nullptr || aCount <= 0)
	{
		return nullptr;
	}
	if (aFrame < 0)
	{
		aFrame = 0;
	}
	if (aFrame >= aCount)
	{
		aFrame = aCount - 1;
	}
	return LoadFrame(thePlant->mSeedType, aState, aFrame);
}

static void SetState(Plant* thePlant, int32_t theState)
{
	thePlant->mFishState = theState;
	thePlant->mFishFrame = 0;
	thePlant->mFishTick = 0;
}

static void AdvanceAnimation(Plant* thePlant)
{
	int32_t aIndex = SeedIndex(thePlant->mSeedType);
	int32_t aCount = 0;
	const FrameSeq* aSeq = SeqOf(aIndex, thePlant->mFishState, &aCount);
	if (aSeq == nullptr || aCount <= 0)
	{
		return;
	}

	thePlant->mFishTick++;
	if (thePlant->mFishTick < aSeq->theTicksPerFrame)
	{
		return;
	}
	thePlant->mFishTick = 0;
	thePlant->mFishFrame++;

	if (thePlant->mFishFrame < aCount)
	{
		return;
	}
	if (aSeq->theLoop)
	{
		thePlant->mFishFrame = 0;
	}
	else
	{
		thePlant->mFishFrame = aCount - 1;
	}
}

static Zombie* FindZombieAhead(Plant* thePlant, int32_t theMaxDistance)
{
	Board* aBoard = thePlant->mBoard;
	if (aBoard == nullptr)
	{
		return nullptr;
	}

	Zombie* aBest = nullptr;
	float aBestX = 0.0f;
	for (Zombie* aZombie : aBoard->mZombies)
	{
		if (aZombie == nullptr || aZombie->mDead || aZombie->mRow != thePlant->mRow)
		{
			continue;
		}
		if (aZombie->mZombiePhase == ZombiePhase::PHASE_ZOMBIE_DYING)
		{
			continue;
		}

		float aZombieX = aZombie->mX;
		float aPlantX = thePlant->mX;
		float aDistance = aZombieX - aPlantX;
		if (aDistance < -20.0f || aDistance > static_cast<float>(theMaxDistance))
		{
			continue;
		}
		if (aBest == nullptr || aZombieX < aBestX)
		{
			aBest = aZombie;
			aBestX = aZombieX;
		}
	}
	return aBest;
}

// 大白饭强化期间伤害翻倍
static int BuffedDamage(Plant* thePlant, int theBaseDamage)
{
	if (thePlant != nullptr && thePlant->mFishBuff > 0)
	{
		return theBaseDamage * 2;
	}
	return theBaseDamage;
}

static void UpdateBluefish(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishState == 1)
	{
		if (thePlant->mFishFrame >= 240)
		{
			SetState(thePlant, 0);
		}
		return;
	}

	if (thePlant->mFishAux % 90 != 0)
	{
		return;
	}

	Zombie* aZombie = FindZombieAhead(thePlant, 700);
	if (aZombie == nullptr)
	{
		return;
	}

	aZombie->TakeDamage(BuffedDamage(thePlant, 100), 0);
	thePlant->mApp->AddPvzpParticle(thePlant->mX + 40, thePlant->mY + 40, static_cast<int32_t>(RenderLayer::RENDER_LAYER_TOP), ParticleEffect::PARTICLE_PUFFSHROOM_MUZZLE);
	SetState(thePlant, 1);
}

static void UpdateGunfish(Plant* thePlant)
{
	thePlant->mFishAux++;
	thePlant->mFishAux2++;

	// 低血糖昏睡
	if (thePlant->mFishState == 0 && thePlant->mFishAux2 > 900 && thePlant->mFishAux % 200 == 0)
	{
		SetState(thePlant, 3);
		thePlant->mFishAux2 = 0;
		return;
	}
	if (thePlant->mFishState == 3)
	{
		if (thePlant->mFishAux % 600 == 0)
		{
			SetState(thePlant, 0);
		}
		return;
	}

	if (thePlant->mFishAux % 60 != 0)
	{
		return;
	}

	Zombie* aZombie = FindZombieAhead(thePlant, 900);
	if (aZombie == nullptr)
	{
		return;
	}
	aZombie->TakeDamage(BuffedDamage(thePlant, 25), 0);
	SetState(thePlant, 1);
}

static void UpdateTokenfish(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishAux % 120 != 0)
	{
		return;
	}
	Zombie* aZombie = FindZombieAhead(thePlant, 500);
	if (aZombie == nullptr)
	{
		return;
	}
	aZombie->TakeDamage(BuffedDamage(thePlant, 20), 0);
	SetState(thePlant, 1);
}

static void UpdateQtanfish(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishAux % 150 != 0)
	{
		return;
	}
	Zombie* aZombie = FindZombieAhead(thePlant, 500);
	if (aZombie == nullptr)
	{
		return;
	}
	aZombie->TakeDamage(BuffedDamage(thePlant, 15), 0);
}

static void UpdateGptfish(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishAux % 1200 != 0)
	{
		return;
	}
	SetState(thePlant, 1);
	// GPT 画师：产一张蓝色大肥鱼卡（把种子栏里最靠前的槽换成可用的蓝色大肥鱼）
	if (thePlant->mBoard != nullptr && thePlant->mBoard->mSeedBank != nullptr)
	{
		SeedBank* aBank = thePlant->mBoard->mSeedBank.get();
		for (int i = 0; i < aBank->mNumPackets; i++)
		{
			SeedPacket& aPacket = aBank->mSeedPackets[i];
			if (aPacket.mPacketType == SeedType::SEED_BLUEFISH && !aPacket.mRefreshing)
			{
				continue;
			}
			aPacket.mPacketType = SeedType::SEED_BLUEFISH;
			aPacket.mRefreshing = false;
			aPacket.mRefreshCounter = 0;
			FishLog("[gpt-card] slot=%d", i);
			break;
		}
	}
}

static void UpdateEatrice(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishAux % 45 != 0)
	{
		return;
	}
	// 电饭煲吃掉的饭变成鲸元
	if (thePlant->mFishAux % 135 == 0 && thePlant->mBoard != nullptr)
	{
		AddYuan(thePlant->mBoard, 1);
	}
	Zombie* aZombie = FindZombieAhead(thePlant, 250);
	if (aZombie == nullptr)
	{
		return;
	}
	aZombie->TakeDamage(BuffedDamage(thePlant, 10), 0);
}

static void UpdateUsersunflower(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishAux % 400 == 0)
	{
		SetState(thePlant, thePlant->mFishState == 0 ? 1 : 0);
	}
	// 用户与向日葵：每 1500 帧给 25 阳光 + 1 鲸元
	if (thePlant->mFishAux % 1500 == 0 && thePlant->mBoard != nullptr)
	{
		thePlant->mBoard->mSunMoney += 25;
		AddYuan(thePlant->mBoard, 1);
	}
}

static void UpdateClaude(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishAux % 150 != 0)
	{
		return;
	}
	Zombie* aZombie = FindZombieAhead(thePlant, 450);
	if (aZombie == nullptr)
	{
		return;
	}
	aZombie->TakeDamage(BuffedDamage(thePlant, 40), 0);
}

static void UpdateRicecooker(Plant* thePlant)
{
	thePlant->mFishAux++;
	if (thePlant->mFishAux % 600 == 0)
	{
		SetState(thePlant, thePlant->mFishState == 0 ? 1 : 0);
	}
	// 电饭煲：每 900 帧产 1 碗大白饭（上限 5 碗）
	if (thePlant->mFishAux % 900 == 0 && thePlant->mBoard != nullptr)
	{
		if (thePlant->mBoard->mFishRice < 5)
		{
			AddRice(thePlant->mBoard, 1);
			FishLog("[rice] +1 total=%d", thePlant->mBoard->mFishRice);
		}
	}
}

}  // namespace

bool IsModSeed(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex);
}

bool IsFishPlant(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex) && theSeedType != SeedType::SEED_RICECOOKER && theSeedType != SeedType::SEED_RICE;
}

bool IsRiceSeed(SeedType theSeedType)
{
	return theSeedType == SeedType::SEED_RICE;
}

bool IsRiceCooker(SeedType theSeedType)
{
	return theSeedType == SeedType::SEED_RICECOOKER;
}

std::string GetName(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	if (!ValidIndex(aIndex))
	{
		return std::string();
	}
	return std::string(DescOf(aIndex).theName);
}

std::string GetToolTip(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	if (!ValidIndex(aIndex))
	{
		return std::string();
	}
	return std::string(DescOf(aIndex).theToolTip);
}

int GetHealth(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex) ? DescOf(aIndex).theHealth : 300;
}

int GetCost(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex) ? DescOf(aIndex).theCost : 100;
}

int GetRefreshTime(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex) ? DescOf(aIndex).theRefreshTime : 750;
}

int GetSubclass(SeedType theSeedType)
{
	int32_t aIndex = SeedIndex(theSeedType);
	return ValidIndex(aIndex) ? DescOf(aIndex).theSubclass : 0;
}

void PlantInit(Plant* thePlant)
{
	if (thePlant == nullptr || !IsModSeed(thePlant->mSeedType))
	{
		return;
	}

	thePlant->mFishState = 0;
	thePlant->mFishTick = 0;
	thePlant->mFishFrame = 0;
	thePlant->mFishAux = 0;
	thePlant->mFishAux2 = 0;

	if (thePlant->mSeedType == SeedType::SEED_BLUEFISH && RandRangeInt(0, 3) == 0)
	{
		// 戴钢盆：加血（视觉上后续用 steelpot.png 叠加）
		thePlant->mPlantHealth += 300;
		thePlant->mPlantMaxHealth += 300;
		thePlant->mFishAux2 = 1;
	}

	FishLog("[init] seed=%d hp=%d max=%d", (int)thePlant->mSeedType, thePlant->mPlantHealth, thePlant->mPlantMaxHealth);
}

void Update(Plant* thePlant)
{
	if (thePlant == nullptr || !IsModSeed(thePlant->mSeedType))
	{
		return;
	}

	AdvanceAnimation(thePlant);

	if (thePlant->mFishBuff > 0)
	{
		thePlant->mFishBuff--;
	}

	if ((thePlant->mFishTick % 60) == 0)
	{
		FishLog("[upd] seed=%d tick=%d state=%d frame=%d hp=%d", (int)thePlant->mSeedType,
			thePlant->mFishTick, thePlant->mFishState, thePlant->mFishFrame, thePlant->mPlantHealth);
	}

	switch (thePlant->mSeedType)
	{
	case SeedType::SEED_BLUEFISH:
		UpdateBluefish(thePlant);
		break;
	case SeedType::SEED_GUNFISH:
		UpdateGunfish(thePlant);
		break;
	case SeedType::SEED_TOKENFISH:
		UpdateTokenfish(thePlant);
		break;
	case SeedType::SEED_QTANFISH:
		UpdateQtanfish(thePlant);
		break;
	case SeedType::SEED_GPTFISH:
		UpdateGptfish(thePlant);
		break;
	case SeedType::SEED_EATRICEFISH:
		UpdateEatrice(thePlant);
		break;
	case SeedType::SEED_USERSUNFLOWER:
		UpdateUsersunflower(thePlant);
		break;
	case SeedType::SEED_CLAUDE:
		UpdateClaude(thePlant);
		break;
	case SeedType::SEED_RICECOOKER:
		UpdateRicecooker(thePlant);
		break;
	default:
		break;
	}
}

// 每种鱼首帧美术在画布里的底部像素行（离线量出来的 alpha 包围盒底），
// 用它当锚点：画布顶部 = 格子底(80) - 底部像素行，鱼脚就落在格子里。
static float ArtBottom(SeedType theSeedType)
{
	switch (theSeedType)
	{
	case SeedType::SEED_BLUEFISH: return 120.0f;
	case SeedType::SEED_GUNFISH: return 117.0f;
	case SeedType::SEED_TOKENFISH: return 121.0f;
	case SeedType::SEED_QTANFISH: return 133.0f;
	case SeedType::SEED_GPTFISH: return 134.0f;
	case SeedType::SEED_EATRICEFISH: return 56.0f;
	case SeedType::SEED_USERSUNFLOWER: return 41.0f;
	case SeedType::SEED_CLAUDE: return 125.0f;
	case SeedType::SEED_RICECOOKER: return 116.0f;
	case SeedType::SEED_RICE: return 96.0f;
	default: return 0.0f;
	}
}

void Draw(Plant* thePlant, Graphics* g)
{
	if (thePlant == nullptr || g == nullptr || !IsModSeed(thePlant->mSeedType))
	{
		return;
	}

	Image* aImage = CurrentFrame(thePlant);
	if (aImage == nullptr)
	{
		FishLog("[draw-null] seed=%d state=%d frame=%d", (int)thePlant->mSeedType, thePlant->mFishState, thePlant->mFishFrame);
		return;
	}

	float aBottom = ArtBottom(thePlant->mSeedType);
	if (aBottom <= 0.0f)
	{
		aBottom = static_cast<float>(aImage->mHeight);
	}
	float aPosX = 40.0f - aImage->mWidth * 0.5f;
	float aPosY = 80.0f - aBottom;
	g->DrawImageF(aImage, aPosX, aPosY);
}

void DrawSeedIcon(Graphics* g, SeedType theSeedType, float thePosX, float thePosY)
{
	if (g == nullptr || !IsModSeed(theSeedType))
	{
		return;
	}

	Image* aImage = LoadFrame(theSeedType, 0, 0);
	FishLog("[icon] seed=%d pos=%.1f,%.1f img=%p", (int)theSeedType, thePosX, thePosY, (void*)aImage);
	if (aImage == nullptr)
	{
		return;
	}

	float aScale = 62.0f / static_cast<float>(std::max(aImage->mWidth, aImage->mHeight));
	int32_t aWidth = static_cast<int32_t>(aImage->mWidth * aScale);
	int32_t aHeight = static_cast<int32_t>(aImage->mHeight * aScale);
	int32_t aDrawX = static_cast<int32_t>(thePosX) + 35 - aWidth / 2;
	int32_t aDrawY = static_cast<int32_t>(thePosY) + 70 - aHeight;
	g->DrawImage(aImage, aDrawX, aDrawY, aWidth, aHeight);
}

void AddYuan(Board* theBoard, int theAmount)
{
	if (theBoard == nullptr || theAmount <= 0)
	{
		return;
	}
	theBoard->mFishYuan += theAmount;
	theBoard->mFishYuanTotal += theAmount;
}

bool SpendYuan(Board* theBoard, int theAmount)
{
	if (theBoard == nullptr || theAmount <= 0 || theBoard->mFishYuan < theAmount)
	{
		return false;
	}
	theBoard->mFishYuan -= theAmount;
	return true;
}

void AddRice(Board* theBoard, int theAmount)
{
	if (theBoard == nullptr || theAmount <= 0)
	{
		return;
	}
	theBoard->mFishRice += theAmount;
}

bool TryUseRice(Board* theBoard)
{
	if (theBoard == nullptr || theBoard->mFishRice <= 0)
	{
		return false;
	}
	theBoard->mFishRice--;
	return true;
}

void OnRicePlanted(Plant* theTargetPlant)
{
	if (theTargetPlant == nullptr || !IsFishPlant(theTargetPlant->mSeedType))
	{
		return;
	}
	// 白饭 buff：强化 20 秒（1200 帧），期间该鱼伤害翻倍；白饭额外给 100 血上限
	theTargetPlant->mFishBuff = 1200;
	theTargetPlant->mPlantHealth += 100;
	theTargetPlant->mPlantMaxHealth += 100;
	if (theTargetPlant->mBoard != nullptr)
	{
		// 有储备大白饭就优先消耗储备，把种饭花的 25 阳光退回去
		if (TryUseRice(theTargetPlant->mBoard))
		{
			theTargetPlant->mBoard->mSunMoney += 25;
		}
	}
	FishLog("[rice-buff] seed=%d hp=%d", (int)theTargetPlant->mSeedType, theTargetPlant->mPlantHealth);
}

void DrawHUD(Board* theBoard, Graphics* g)
{
	if (theBoard == nullptr || g == nullptr || theBoard->mApp->mGameScene != GameScenes::SCENE_PLAYING)
	{
		return;
	}

	std::string aText = std::format("鲸元 {}   白饭 {}", theBoard->mFishYuan, theBoard->mFishRice);
	PvzpDrawString(g, aText, 1250, 44, Sexy::FONT_HOUSEOFTERROR16, Color(255, 240, 200),
		DrawStringJustification::DS_ALIGN_RIGHT);
}

}  // namespace FishMod
