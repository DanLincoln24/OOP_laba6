#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using Amount = std::int64_t;
inline constexpr Amount max_amount = 1'000'000'000;

struct Client {
    int id;
    std::string name;
};

struct Transaction {
    int id;
    int account_id;
    Amount amount;
};

class Account {
    int id_;
    int client_id_;
    std::string name_;
    Amount balance_ = 0;

    friend class BankCommands;

public:
    Account(int id, int client_id, std::string name);
    Account(const Account&) = delete;
    Account& operator=(const Account&) = delete;
    virtual ~Account() = default;

    int id() const { return id_; }
    int client_id() const { return client_id_; }
    const std::string& name() const { return name_; }
    Amount balance() const { return balance_; }

    virtual std::string_view type() const = 0;
    virtual Amount credit_limit() const { return 0; }
    virtual Amount annual_income() const { return 0; }
    virtual bool accepts_balance(Amount balance) const;
};

class CurrentAccount : public Account {
public:
    using Account::Account;
    std::string_view type() const override { return "Current"; }
};

class SavingsAccount : public Account {
    int rate_;

public:
    SavingsAccount(int id, int client_id, std::string name, int rate);
    std::string_view type() const override { return "Savings"; }
    Amount annual_income() const override;
};

class CreditAccount : public Account {
    Amount limit_;

public:
    CreditAccount(int id, int client_id, std::string name, Amount limit);
    std::string_view type() const override { return "Credit"; }
    Amount credit_limit() const override { return limit_; }
    bool accepts_balance(Amount balance) const override;
};

class Criterion {
public:
    virtual ~Criterion() = default;
    virtual bool matches(const Account& account) const = 0;
};

class AllAccounts : public Criterion {
public:
    bool matches(const Account&) const override { return true; }
};

class BalanceCriterion : public Criterion {
    Amount minimum_;

public:
    explicit BalanceCriterion(Amount minimum) : minimum_(minimum) {}
    bool matches(const Account& account) const override;
};

class TypeCriterion : public Criterion {
    std::string type_;

public:
    explicit TypeCriterion(std::string_view type) : type_(type) {}
    bool matches(const Account& account) const override;
};

class BankStore {
    std::map<int, Client> clients_;
    std::map<int, std::unique_ptr<Account>> accounts_;
    std::map<int, Transaction> transactions_;

    friend class BankCommands;
    friend class BankQueries;
};

class BankCommands {
    BankStore& store_;

    bool valid_balance(const Account& account, Amount balance) const;

public:
    explicit BankCommands(BankStore& store) : store_(store) {}

    bool add_client(int id, std::string name);
    bool edit_client(int id, std::string name);
    bool erase_client(int id);

    bool add_account(std::unique_ptr<Account> account);
    bool edit_account(int id, int client_id, std::string name);
    bool erase_account(int id);
    std::size_t erase_accounts(const Criterion& criterion);

    bool add_transaction(int id, int account_id, Amount amount);
    bool edit_transaction(int id, Amount amount);
    bool erase_transaction(int id);
};

struct AccountStats {
    std::size_t count = 0;
    Amount total = 0;

    double average() const;
};

class BankQueries {
    const BankStore& store_;

public:
    explicit BankQueries(const BankStore& store) : store_(store) {}

    const Client* find_client(int id) const;
    const Account* find_account(int id) const;
    const Transaction* find_transaction(int id) const;

    std::vector<const Account*> select(const Criterion& criterion) const;
    AccountStats stats(const Criterion& criterion) const;
    std::vector<const Account*> top(std::size_t count) const;
};
