// The story quests as the game defines them, written once to <qa>/quests when a file named
// <qa>/want-quests exists: every step, what finishes it, and where the waypoint should take you.
#include "X/Common/Definitions/QuestDefinition.h"
#include "X/Common/SNO/SNOTOC.h"
#include <unistd.h>

static void CampaignQuests(const std::string &base)
{
    static bool done;
    if (done || access((base + "want-quests").c_str(), F_OK)) return;
    done = true;
    FILE *f = fopen((base + "quests.tmp").c_str(), "w");
    if (!f) return;
    PooledSNONameList list(GetSnoNameListPool());
    SNOFileEnumerateSNOsForGroup(QUEST_SNO, &list);
    POS pos = list.GetHeadPosition();
    while (pos)
    {
        const SNO sno = list.GetNext(pos).snoHandle;
        ScopedQuestDefinitionLockR quest(sno);
        if (!quest || quest->eQuestType != 0) continue;  // the main story
        fprintf(f, "QUEST %d act %d %s\n", (int)sno, (int)quest->eAct, SNOToString(QUEST_SNO, sno).str());
        for (uint32 i = 0; i < quest->serQuestSteps.dwSize / sizeof(QuestStep); ++i)
        {
            const QuestStep &step = quest->arQuestSteps[i];
            fprintf(f, " STEP %d flags %x \"%s\"", step.nUID, step.dwFlags, step.serStepName.dwSize ? &step.szStepName_VariableArray[0] : "");
            for (SNO area : step.snoWaypointLevelAreas)
                if (area != SNO_NONE) fprintf(f, " area %s", SNOToString(LEVELAREA_SNO, area).str());
            fprintf(f, "\n");
            for (uint32 j = 0; j < step.serStepObjectiveSets.dwSize / sizeof(QuestStepObjectiveSet); ++j)
            {
                const QuestStepObjectiveSet &set = step.arStepObjectiveSets[j];
                for (uint32 k = 0; k < set.serStepObjectives.dwSize / sizeof(QuestStepObjective); ++k)
                {
                    const QuestStepObjective &o = set.arStepObjectives[k];
                    fprintf(f, "  to %d type %d n %d %d", set.nNextStepUID, (int)o.eObjectiveType, o.nParam1, o.nParam2);
                    for (const SNOName *n : {&o.snoname1, &o.snoname2})
                        if (n->snoHandle != SNO_NONE) fprintf(f, " %s", SNOToString(n->snoGroup, n->snoHandle).str());
                    if (o.serParam1.dwSize) fprintf(f, " \"%s\"", &o.szParam1_VariableArray[0]);
                    fprintf(f, "\n");
                }
            }
        }
    }
    fclose(f);
    rename((base + "quests.tmp").c_str(), (base + "quests").c_str());
}

// What the current step of each active story quest waits for, one line each: T <quest> <type>
// <count so far> <done> <target>. Types are the game's: 0 talk, 1 own an item, 2 kill, 3 use,
// 4 enter an area, 6 enter a world, 7 reach a place, 11 kill a group, 12 and 13 anything else.
// Y names the areas the waypoint map would suggest.
static void CampaignObjectives(FILE *f)
{
    auto *g = QuestsGetQuestGlobals();
    POS pos = g ? g->tQuestInstanceList.GetHeadPosition() : nullptr;
    while (pos)
    {
        const QuestInstance &q = g->tQuestInstanceList.GetNext(pos);
        if (q.eInstanceState != QUEST_INSTANCE_ACTIVE) continue;
        ScopedQuestDefinitionLockR quest(q.snoQuest);
        if (!quest || quest->eQuestType != 0) continue;
        for (uint32 i = 0; i < quest->serQuestSteps.dwSize / sizeof(QuestStep); ++i)
        {
            const QuestStep &step = quest->arQuestSteps[i];
            if (step.nUID != q.nCurrentStepUID) continue;
            for (SNO area : step.snoWaypointLevelAreas)
                if (area != SNO_NONE) fprintf(f, "Y %s\n", SNOToString(LEVELAREA_SNO, area).str());
            int n = 0;
            for (uint32 j = 0; j < step.serStepObjectiveSets.dwSize / sizeof(QuestStepObjectiveSet); ++j)
            {
                const QuestStepObjectiveSet &set = step.arStepObjectiveSets[j];
                for (uint32 k = 0; k < set.serStepObjectives.dwSize / sizeof(QuestStepObjective) && n < 20; ++k, ++n)
                {
                    const QuestStepObjective &o = set.arStepObjectives[k];
                    const bool sno = o.snoname1.snoHandle != SNO_NONE;
                    fprintf(f, "T %d %d %d %d %s\n", (int)q.snoQuest, (int)o.eObjectiveType, q.arObjectiveState[n], (int)q.arObjectiveCompleted[n],
                            sno ? SNOToString(o.snoname1.snoGroup, o.snoname1.snoHandle).str() : o.serParam1.dwSize ? &o.szParam1_VariableArray[0] : "-");
                }
            }
        }
    }
}
