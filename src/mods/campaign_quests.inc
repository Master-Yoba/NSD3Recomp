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
