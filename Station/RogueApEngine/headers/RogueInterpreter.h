#ifndef ROGUE_INTERPRETER_H
#define ROGUE_INTERPRETER_H

#include "AnalyzerFindings.h"
#include "ApStatusEstimate.h"
class RogueInterpreter {
public:
    ApStatusEstimate interpret(const AnalyzerFindings&);
private:

};

#endif
