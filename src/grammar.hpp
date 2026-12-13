#pragma once
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

struct GrammarError : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

struct FormatError : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

class Grammar
{
public:
    Grammar(std::set<char> variables, std::set<char> terminals, char start);
    void addRule(char lhs, const std::string &rhs);

    const std::set<char> variables() const;
    const std::set<char> terminals() const;
    char startSymbol() const;
    const std::map<char, std::set<std::string>> &rules() const;

    Grammar CNFConvert() const;
    std::pair<std::vector<std::vector<std::set<char>>> , bool> isDerivedCYK(std::string w) const;
    void displayCYK(std::vector<std::vector<std::set<char>>> table);
    void display();

    // Printable name of a symbol: the letter itself, or "<Xn>" for extra fresh variables
    std::string symbolName(char c) const;

private:
    std::set<char> variables_;
    std::set<char> terminals_;
    char start_;
    std::map<char, std::set<std::string>> rules_;
    // Fresh variables created after A-Z ran out, mapped to their display number (1, 2, ...)
    std::map<char, int> extraVariables_;

    std::string setToString(const std::set<char> &inSet) const;
    std::vector<char> inDisplayOrder(const std::set<char> &symbols) const;
    void addStartVariable();
    std::set<std::string> getAllOccurences(std::string rhs, const std::set<char> &targets);
    void getAllOcurrencesRecursive(const std::string &str, const std::set<char> &targets, int index, std::string current, std::set<std::string> &results);
    char freshVariable();
    void eliminateUnitRules();
    void eliminateEpsilonRules();
    void breakLongRules();
};
