#ifndef WRATH_ONLINE_OPTIONS_H
#define WRATH_ONLINE_OPTIONS_H
static const unsigned wrath_rule_counts[6]={6,5,4,3,3,2};
static const char *wrath_rule_labels[6]={"Turn limit","Turn timer","Arena timer","Mana","Arena combat","Overlord killed"};
static const char *wrath_rule_choices[6][6]={{"Off","20 turns","25 turns","30 turns","35 turns","40 turns"},{"Off","30 seconds","60 seconds","90 seconds","120 seconds"},{"Off","60 seconds","90 seconds","120 seconds"},{"Meager","Normal","Mega"},{"All battles","Human battles","No battles"},{"Player out","Player in"}};
static const char *wrath_rule_keys[6]={"w_turnLimit:","w_moveTime:","w_roundTime:","w_manaMultiplier:","w_combatType:","w_goddeath:"};
static const char *wrath_rule_values[6][6]={{"0","20","25","30","35","40"},{"0","30","60","90","120"},{"0","60","90","120"},{"0.5","1","2"},{"0","1","2"},{"1","0"}};
static int wrath_options_valid(const unsigned *levels,const unsigned *rules){for(unsigned i=0;i<4;i++)if(levels[i]<1||levels[i]>3)return 0;for(unsigned i=0;i<6;i++)if(rules[i]>=wrath_rule_counts[i])return 0;return 1;}
#endif
