/* scenarios.h - 12 preset HR demo scenarios (+ reset to baseline as scenario 0) */
#ifndef SCENARIOS_H
#define SCENARIOS_H

#define SCENARIO_COUNT 12

const char *scenarioTitle(int n);
/* Runs scenario n (0 = reset to baseline). Writes one step per line into outSummary.
 * Returns 0 on success, or an ErrorCode value if the dataset could not be loaded. */
int runScenario(int n, char *outSummary, int size);

#endif
