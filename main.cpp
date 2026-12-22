#include "bank.h"

#include <functional>
#include <iomanip>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

struct InputClosed {};

struct MenuAction {
    std::string_view title;
    std::function<void()> run;
};

using Actions = std::vector<MenuAction>;
using AccountFactory = std::function<std::unique_ptr<Account>(int, int, std::string)>;
using CriterionFactory = std::function<std::unique_ptr<Criterion>()>;
using AccountFactories = std::map<std::string, AccountFactory>;
using CriterionFactories = std::map<std::string, CriterionFactory>;

std::string read_line(std::string_view prompt) {
    std::cout << prompt;
    std::string line;
    if (!std::getline(std::cin, line)) {
        throw InputClosed{};
    }
    return line;
}

template<class T>
T read_number(std::string_view prompt) {
    std::istringstream input(read_line(prompt));
    T value;
    char extra;
    if (!(input >> value) || (input >> extra)) {
        throw std::invalid_argument("Enter a whole number");
    }
    return value;
}

void menu(std::string_view title, const Actions& actions) {
    for (;;) {
        std::cout << '\n' << title << '\n';
        for (std::size_t i = 0; i < actions.size(); ++i) {
            std::cout << i + 1 << ". " << actions[i].title << '\n';
        }
        std::cout << "0. Back / exit\n";

        try {
            const int choice = read_number<int>("> ");
            if (choice == 0) {
                return;
            }
            if (choice < 0 || static_cast<std::size_t>(choice) > actions.size()) {
                throw std::invalid_argument("Unknown menu item");
            }
            actions[choice - 1].run();
        } catch (const std::invalid_argument& error) {
            std::cout << error.what() << '\n';
        }
    }
}

template<class Factory>
const auto& choose(const std::map<std::string, Factory>& factories, std::string_view prompt) {
    std::size_t i = 1;
    for (const auto& entry : factories) {
        std::cout << i++ << ". " << entry.first << '\n';
    }

    const int choice = read_number<int>(prompt);
    if (choice < 1 || static_cast<std::size_t>(choice) > factories.size()) {
        throw std::invalid_argument("Unknown option");
    }
    return *std::next(factories.begin(), choice - 1);
}

void status(bool ok) {
    std::cout << (ok ? "OK\n" : "Rejected\n");
}

void print(const Client& client) {
    std::cout << client.id << ' ' << client.name << '\n';
}

void print(const Account& account) {
    std::cout << account.id() << ' ' << account.type() << ' ' << account.name()
              << " | client: " << account.client_id()
              << " | balance: " << account.balance()
              << " | annual income: " << account.annual_income()
              << " | credit limit: " << account.credit_limit() << '\n';
}

void print(const Transaction& transaction) {
    std::cout << transaction.id << " | account: " << transaction.account_id
              << " | amount: " << transaction.amount << '\n';
}

template<class Record>
void print_found(const Record* record) {
    if (record) {
        print(*record);
    } else {
        std::cout << "Not found\n";
    }
}

void print_accounts(const std::vector<const Account*>& accounts) {
    std::cout << "Accounts: " << accounts.size() << '\n';
    for (const Account* account : accounts) {
        print(*account);
    }
}

void client_menu(BankCommands& commands, const BankQueries& queries) {
    menu("Clients", {
        {"Add", [&] {
            const int id = read_number<int>("Client ID: ");
            status(commands.add_client(id, read_line("Name: ")));
        }},
        {"Find", [&] {
            print_found(queries.find_client(read_number<int>("Client ID: ")));
        }},
        {"Edit", [&] {
            const int id = read_number<int>("Client ID: ");
            status(commands.edit_client(id, read_line("New name: ")));
        }},
        {"Delete", [&] {
            status(commands.erase_client(read_number<int>("Client ID: ")));
        }}
    });
}

void account_menu(BankCommands& commands, const BankQueries& queries,
                  const AccountFactories& accounts, const CriterionFactories& criteria) {
    const auto make_criterion = [&] {
        const auto& option = choose(criteria, "Criterion: ");
        return option.second();
    };

    menu("Accounts", {
        {"Add", [&] {
            const auto& factory = choose(accounts, "Account type: ").second;
            const int id = read_number<int>("Account ID: ");
            const int client_id = read_number<int>("Client ID: ");
            status(commands.add_account(factory(id, client_id, read_line("Name: "))));
        }},
        {"Find", [&] {
            print_found(queries.find_account(read_number<int>("Account ID: ")));
        }},
        {"Edit", [&] {
            const int id = read_number<int>("Account ID: ");
            const int client_id = read_number<int>("Client ID: ");
            status(commands.edit_account(id, client_id, read_line("New name: ")));
        }},
        {"Delete", [&] {
            status(commands.erase_account(read_number<int>("Account ID: ")));
        }},
        {"Select by criterion", [&] {
            const auto criterion = make_criterion();
            print_accounts(queries.select(*criterion));
        }},
        {"Count, sum and average by criterion", [&] {
            const auto criterion = make_criterion();
            const auto stats = queries.stats(*criterion);
            std::cout << "Count: " << stats.count << " | sum: " << stats.total
                      << " | average: " << std::fixed << std::setprecision(2)
                      << stats.average() << '\n';
        }},
        {"Top N by balance", [&] {
            const int count = read_number<int>("N: ");
            if (count < 0) {
                throw std::invalid_argument("N must be nonnegative");
            }
            print_accounts(queries.top(static_cast<std::size_t>(count)));
        }},
        {"Delete by criterion", [&] {
            const auto criterion = make_criterion();
            const auto removed = commands.erase_accounts(*criterion);
            std::cout << "Deleted: " << removed << '\n';
        }}
    });
}

void transaction_menu(BankCommands& commands, const BankQueries& queries) {
    menu("Transactions", {
        {"Add", [&] {
            const int id = read_number<int>("Transaction ID: ");
            const int account_id = read_number<int>("Account ID: ");
            status(commands.add_transaction(id, account_id, read_number<Amount>("Amount: ")));
        }},
        {"Find", [&] {
            print_found(queries.find_transaction(read_number<int>("Transaction ID: ")));
        }},
        {"Edit", [&] {
            const int id = read_number<int>("Transaction ID: ");
            status(commands.edit_transaction(id, read_number<Amount>("New amount: ")));
        }},
        {"Delete", [&] {
            status(commands.erase_transaction(read_number<int>("Transaction ID: ")));
        }}
    });
}

}

int main() {
    BankStore store;
    BankCommands commands(store);
    const BankQueries queries(store);

    const AccountFactories accounts{
        {"Credit", [](int id, int client, std::string name) {
            return std::make_unique<CreditAccount>(id, client, std::move(name),
                                                   read_number<Amount>("Credit limit: "));
        }},
        {"Current", [](int id, int client, std::string name) {
            return std::make_unique<CurrentAccount>(id, client, std::move(name));
        }},
        {"Savings", [](int id, int client, std::string name) {
            return std::make_unique<SavingsAccount>(id, client, std::move(name),
                                                    read_number<int>("Annual rate (basis points): "));
        }}
    };

    const CriterionFactories criteria{
        {"All accounts", [] { return std::make_unique<AllAccounts>(); }},
        {"Minimum balance", [] {
            return std::make_unique<BalanceCriterion>(read_number<Amount>("Minimum balance: "));
        }},
        {"Type", [&] {
            const auto& option = choose(accounts, "Account type: ");
            return std::make_unique<TypeCriterion>(option.first);
        }}
    };

    std::cout << "Bank | All amounts are in cents. Use negative amounts for withdrawals.\n";
    try {
        menu("Bank", {
            {"Clients", [&] { client_menu(commands, queries); }},
            {"Accounts", [&] { account_menu(commands, queries, accounts, criteria); }},
            {"Transactions", [&] { transaction_menu(commands, queries); }}
        });
    } catch (const InputClosed&) {}
}
