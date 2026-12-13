#include "grammar.hpp"
#include <string>
#include <vector>
#include <iostream>
#include <iomanip>
#include <algorithm>
using namespace std;

Grammar::Grammar(std::set<char> variables, std::set<char> terminals, char start)
    : variables_(std::move(variables)), terminals_(std::move(terminals)), start_(start)
{
    if (variables_.empty())
        throw GrammarError("Variable set can't be empty.");

    for (char c : variables_)
    {
        if (terminals_.count(c))
        {
            throw GrammarError("The same symbol was found in both the set of variables and the set of terminals.");
        }
    }

    if (variables_.find(start_) == variables_.end())
        throw GrammarError("The set of variables doesn't include the starting variable.");
}

const std::map<char, std::set<std::string>> &Grammar::rules() const
{
    return rules_;
}

char Grammar::startSymbol() const
{
    return start_;
}

// Epsilon is represented as '#' in text and as an empty string "" internally
void Grammar::addRule(char lhs, const std::string &rhs)
{
    if (variables_.count(lhs) == 0)
    {
        throw GrammarError("The variable on the left-hand side is not in the set of variables.");
    }

    if (!rhs.empty())
    {
        for (char c : rhs)
        {
            if (variables_.count(c) == 0 && terminals_.count(c) == 0)
            {
                throw GrammarError("The variable/terminal: " + std::string(1, c) + " was not found in the set of variables or the set of terminals.");
            }
        }
    }

    if (!rules_[lhs].insert(rhs).second)
        throw GrammarError("The rule already exists.");
}

const std::set<char> Grammar::variables() const
{
    return variables_;
}

const std::set<char> Grammar::terminals() const
{
    return terminals_;
}

static bool isLetter(char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
}

// freshVariable provides new variables in case the CNF conversion needs new variables.
// It first uses the capital letters that are not yet used. Once those run out, it uses the
// remaining (non-letter) byte values as internal symbols, which are displayed as <X1>, <X2>, ...
char Grammar::freshVariable()
{
    for (char c = 'A'; c <= 'Z'; ++c)
    {
        if (!variables_.count(c) && !terminals_.count(c))
        {
            variables_.insert(c);
            return c;
        }
    }

    for (int code = 1; code < 256; ++code) // Skip 0 so a symbol is never the null character
    {
        char c = static_cast<char>(code);
        if (isLetter(c) || variables_.count(c) || terminals_.count(c))
            continue;
        variables_.insert(c);
        int number = static_cast<int>(extraVariables_.size()) + 1;
        extraVariables_[c] = number;
        return c;
    }
    throw GrammarError("Ran out of symbols for new variables during CNF conversion.");
}

std::string Grammar::symbolName(char c) const
{
    auto it = extraVariables_.find(c);
    if (it != extraVariables_.end())
        return "<X" + std::to_string(it->second) + ">";
    return std::string(1, c);
}

void Grammar::addStartVariable()
{
    char ogStart = start_;
    start_ = freshVariable();
    addRule(start_, std::string(1, ogStart));
}

/*
First step is eliminating the epsilon rules (except on the start variable) and keeping track of all
nullable variables.
set<char> nullableVariables keeps track of all nullable variables over the whole grammar; persistent.
When adding the new rules, epsilon is not re-added to a variable already known to be nullable,
so its epsilon rule isn't brought back.
Second step: 1. Collecting all rules that need to be added to compensate for the removed epsilon rules
map<char, set<string>> additions keep track of all the rules to be added with their LHS variable
set<char> targetsInRule used to collect nullable variables in a single rule to pass to getAllOccurences()
which gets all combinations of this rule after removing each occurence of all variables together.
set<string> addedRhs stores all the occurences returned by getAllOccurences() to be stored in additions
All of these steps are repeated as long as changedSomething is true (if something is changed in the grammar)
*/
void Grammar::eliminateEpsilonRules()
{
    bool changedSomething = true;
    std::set<char> nullableVariables = {}; // To collect all nullable variables over the whole grammar
    while (changedSomething)
    {
        changedSomething = false;
        // First step: eliminate the epsilon rules and keep track of the variables that had these rules
        for (auto &[key, inner_set] : rules_)
        {
            if (key != start_ && inner_set.erase("") > 0) // Only remove the epsilon rules
            {
                changedSomething = true;
                nullableVariables.insert(key);
            }
        }

        if (!changedSomething)
            continue;

        // Second step, replace the occurences of these variables
        // First, collect all of the rules that should be added
        std::map<char, std::set<std::string>> additions; // Another map to collect all of the rules to be added, by LHS
        for (auto &[lhs, inner_set] : rules_)
        {
            for (const std::string &rhs : inner_set)
            {
                std::set<char> targetsInRule; // A set to collect all of the nullable variables in a single rule
                for (char c : rhs)
                    if (nullableVariables.count(c) != 0)
                        targetsInRule.insert(c);

                if (targetsInRule.empty()) // No nullable variables appear
                    continue;

                std::set<std::string> addedRhs = getAllOccurences(rhs, targetsInRule);
                if (nullableVariables.count(lhs)) addedRhs.erase("");
                additions[lhs].insert(addedRhs.begin(), addedRhs.end());
            }
        }

        // Then, add all of the rules in their respective places
        for (const auto &pair : additions)
            rules_[pair.first].insert(pair.second.begin(), pair.second.end());
    }
}

std::set<std::string> Grammar::getAllOccurences(std::string rhs, const std::set<char> &targets)
{
    std::set<std::string> results = {};
    getAllOcurrencesRecursive(rhs, targets, 0, "", results);
    return results;
}

// The recursive function iterates over the string to get all combinations of removal of the variable from the RHS of the rule
// It gets the combinations by building up strings starting from an empty string and inserting them all in a set @results that it returns
void Grammar::getAllOcurrencesRecursive(const std::string &str, const std::set<char> &targets, int index, std::string current, std::set<std::string> &results)
{
    // Base case, we have reached the end of the string
    if (index == static_cast<int>(str.length()))
    {
        if (current != str)
        {
            results.insert(current);
        }
        return;
    }

    if (targets.count(str[index]) != 0)
    {
        // Since we encountered the variable we want to remove, we have two choices at each encounter.
        // The first one is to include the target and keep iterating
        getAllOcurrencesRecursive(str, targets, index + 1, current + str[index], results);

        // The second choice is to not include the target and keep iterating
        getAllOcurrencesRecursive(str, targets, index + 1, current, results);
    }
    else
    {
        // If the character encountered is not the target, we always incldue it
        getAllOcurrencesRecursive(str, targets, index + 1, current + str[index], results);
    }
}

void Grammar::eliminateUnitRules()
{
    bool changedSomething = true;
    std::map<char, std::set<char>> removedUnits;
    while (changedSomething)
    {
        changedSomething = false;
        // First step: Collect all LHS and RHS that need to be removed.
        std::map<char, std::set<char>> toRemove;
        for (const auto &[lhs, alternatives] : rules_)
            for (const std::string &rule : alternatives)
                // Find any A->B and add them to toRemove
                if (rule.length() == 1 && variables_.count(rule[0]) > 0)
                {
                    changedSomething = true;
                    toRemove[lhs].insert(rule[0]);
                }

        if (!changedSomething)
            break;

        // Second step: Collect all rules to add
        std::map<char, std::set<std::string>> toAdd;
        for (const auto &[lhs, rhs] : toRemove)
        {
            // Find all B->u
            // The iterator lhs here is A and rhs is all B's
            // Get all the alternatives for B in rules_ and add them to A in toAdd
            // Copy the alternatives of B to A in toAdd
            for (char c : rhs)
            {
                if (c == lhs)
                    continue; // Would be a meaningless cycle
                const auto &src = rules_[c];
                toAdd[lhs].insert(src.begin(), src.end());
            }
        }

        // Third step: Remove all the unit rules
        for (const auto &[lhs, rhs] : toRemove)
            // Iterate over A->B in toRemove and delete B from A in rules_
            for (char c : rhs)
                rules_[lhs].erase(std::string(1, c));

        // Record them for later cycles
        for (const auto &[lhs, targets] : toRemove)
            removedUnits[lhs].insert(targets.begin(), targets.end());

        // Fourth step: Remove all the unit rules that were already removed from the toAdd collection
        for (auto &[lhs, alternatives] : removedUnits)
        {
            auto it = toAdd.find(lhs);
            if (it == toAdd.end())
                continue;
            for (char c : alternatives)
                it->second.erase(std::string(1, c));
        }

        // Fifth step: Add the rules
        for (const auto &[lhs, alternatives] : toAdd)
            // Iterator lhs here is A
            // Add all the alternatives copied from B to the alternatives of A
            rules_[lhs].insert(alternatives.begin(), alternatives.end());
    }
}

/*
    This function will perform two steps:
    1. Terminal Cleanup: Break up the rules that contain more than one terminal on the RHS
    by creating a chain of new variables for every terminal so that the RHS only contains
    variables.
    2. Variable Cleanup: After the long rules only contain variables next to each other,
    break up these rules to a chain so that each rule contains at most two variables
*/
void Grammar::breakLongRules()
{
    // First step: Collect all long rules
    // longRules contains all rules in focus, including rules that need terminal cleanup (k>=2)
    // and rules that need to be broken down to chains (k>=3).
    std::map<char, std::set<std::string>> longRules;
    std::map<char, char> terminalToVariable; // Lookup table for variables assigned to terminals when cleaning up terminals
    std::map<std::string, char> suffixToVariable; // Lookup table for chain variables, so equal rule endings share one variable

    for (const auto &[lhs, alternatives] : rules_)
        for (const auto &alternative : alternatives)
            if (alternative.length() >= 2)
                longRules[lhs].insert(alternative);

    for (const auto &[lhs, alternatives] : longRules)
    {
        for (const auto &alternative : alternatives)
        {
            std::string cleaned; // The rule produced after cleaning up terminals
            for (char c : alternative)
            {
                if (terminals_.count(c)) // If this is a terminal, it needs cleanup
                {
                    if (terminalToVariable.find(c) == terminalToVariable.end()) // If this is a terminal we didn't encounter before
                    {
                        char u = freshVariable();            // Assign a variable to this terminal
                        terminalToVariable[c] = u;           // Record the variable
                        rules_[u].insert(std::string(1, c)); // Add a rule for the variable -> terminal
                    }
                    cleaned += terminalToVariable[c];
                }
                else
                    cleaned += c; // Add the variable to cleaned, gradually forming the new rule
            }
            rules_[lhs].erase(alternative); // Remove the original rule after cleaning it

            // Break the rule into a chain: lhs -> c0 V1, V1 -> c1 V2, ..., Vlast -> (last two symbols).
            // Each chain variable derives exactly the rest of the rule after its position, so if
            // another rule already created a variable for the same ending, reuse it and stop.
            char lhsVariable = lhs;
            size_t i = 0;
            bool reused = false;
            while (cleaned.length() - i > 2)
            {
                std::string suffix = cleaned.substr(i + 1);
                auto found = suffixToVariable.find(suffix);
                if (found != suffixToVariable.end())
                {
                    rules_[lhsVariable].insert(std::string(1, cleaned[i]) + found->second);
                    reused = true;
                    break;
                }
                char rhsVariable = freshVariable(); // Generate a new variable for this ending
                suffixToVariable[suffix] = rhsVariable;
                rules_[lhsVariable].insert(std::string(1, cleaned[i]) + rhsVariable);
                lhsVariable = rhsVariable; // Pass the RHS variable to the next rule in the chain
                ++i;
            }
            if (!reused)
                rules_[lhsVariable].insert(cleaned.substr(i)); // The last two variables are allowed together
        }
    }
}

Grammar Grammar::CNFConvert() const
{
    Grammar result = *this; // Copy the current grammar into a new object
    result.addStartVariable();
    result.eliminateEpsilonRules();
    result.eliminateUnitRules();
    result.breakLongRules();
    return result;
}

std::pair<std::vector<std::vector<std::set<char>>> , bool> Grammar::isDerivedCYK(std::string w) const
{
    if (w.length() == 0)
    {
        if (rules_.at(start_).count("") > 0)
            return {{}, true};
        else
            return {{}, false};
    }

    int n = w.length();
    std::vector<std::vector<std::set<char>>> table(n, std::vector<std::set<char>>(n));
    std::pair<std::vector<std::vector<std::set<char>>> , bool> ret;

    for (int i = 0; i < n; i++)
        for (auto &[variable, alternatives] : rules_)
            // Check if there's A->b and b=w[i]
            if (alternatives.count(std::string(1, w[i])) != 0)
                table[i][i].insert(variable);

    for (int l = 2; l <= n; l++)
        for (int i = 0; i <= n - l; i++)
        {
            int j = i + l - 1;
            for (int k = i; k <= j - 1; k++)
                for (const auto &[variable, alternatives] : rules_) // For each rule A->BC
                    for (const auto &alternative : alternatives)
                        if (alternative.length() == 2                      // Check that the rule is BC, not a terminal
                            && table[i][k].count(alternative[0]) != 0      // If [i][k] contains B
                            && table[k + 1][j].count(alternative[1]) != 0) // and [k+1][j] contains C
                            table[i][j].insert(variable);                  // Put A in cell [i][j]
        }

    ret.first = table;
    ret.second = table[0][n - 1].count(start_) != 0;
    return ret;
}

void Grammar::displayCYK(std::vector<std::vector<std::set<char>>> table)
{
    int width = 0;
    std::cout << "\n\nCYK TABLE:\n";

    for (size_t row = 0; row < table.size(); row++)
    {
        for (size_t col = 0; col < table[row].size(); col++)
        {
            std::string setString = setToString(table[row][col]);
            width = max(width, (int)setString.length());
        }
    }

    width += 2; // for padding

    for (size_t r = 0; r < table.size(); r++)
    {
        for (size_t c = 0; c < table[r].size(); c++)
        {
            std::cout << left << setw(width) << setToString(table[r][c]);
        }
        std::cout << '\n';
    }
    std::cout << '\n';
}
// Orders symbols for printing: letters first (alphabetically), then extra variables (<X1>, <X2>, ...)
std::vector<char> Grammar::inDisplayOrder(const std::set<char> &symbols) const
{
    std::vector<char> ordered(symbols.begin(), symbols.end());
    auto rank = [this](char c)
    {
        auto it = extraVariables_.find(c);
        return std::make_pair(it == extraVariables_.end() ? 0 : it->second, static_cast<int>(c));
    };
    std::sort(ordered.begin(), ordered.end(), [&](char a, char b)
              { return rank(a) < rank(b); });
    return ordered;
}

std::string Grammar::setToString(const std::set<char> &inSet) const
{
    if (inSet.empty())
        return "__";
    std::string result;

    for (char symbol : inDisplayOrder(inSet))
    {
        if (!result.empty())
            result += ", ";
        result += symbolName(symbol);
    }

    return result;
}

void Grammar::display()
{
    std::set<char> lhsVariables;
    for (const auto &pair : rules_)
        lhsVariables.insert(pair.first);

    std::cout << "Start variable: " << symbolName(start_) << '\n';
    std::cout << "RULES: " << '\n';
    for (char lhs : inDisplayOrder(lhsVariables))
    {
        bool isFirstAlt = true;
        std::cout << symbolName(lhs) << " -> ";
        for (const auto &alternative : rules_.at(lhs))
        {
            if (!isFirstAlt)
                std::cout << " | ";
            if (alternative.empty())
                std::cout << '#';
            else
                for (char symbol : alternative)
                    std::cout << symbolName(symbol);
            isFirstAlt = false;
        }
        std::cout << '\n';
    }
}
