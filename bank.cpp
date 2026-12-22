#include "bank.h"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <utility>

namespace {

bool valid_amount(Amount amount) {
    return amount != 0 && -max_amount <= amount && amount <= max_amount;
}

}

Account::Account(int id, int client_id, std::string name)
    : id_(id), client_id_(client_id), name_(std::move(name)) {}

bool Account::accepts_balance(Amount balance) const {
    return balance >= 0;
}

SavingsAccount::SavingsAccount(int id, int client_id, std::string name, int rate)
    : Account(id, client_id, std::move(name)), rate_(rate) {
    if (rate < 1 || rate > 10'000) {
        throw std::invalid_argument("Rate must be between 1 and 10000 basis points");
    }
}

Amount SavingsAccount::annual_income() const {
    return balance() * rate_ / 10'000;
}

CreditAccount::CreditAccount(int id, int client_id, std::string name, Amount limit)
    : Account(id, client_id, std::move(name)), limit_(limit) {
    if (limit < 1 || limit > max_amount) {
        throw std::invalid_argument("Credit limit is out of range");
    }
}

bool CreditAccount::accepts_balance(Amount balance) const {
    return balance >= -limit_;
}

bool BalanceCriterion::matches(const Account& account) const {
    return account.balance() >= minimum_;
}

bool TypeCriterion::matches(const Account& account) const {
    return account.type() == type_;
}

bool BankCommands::valid_balance(const Account& account, Amount balance) const {
    return -max_amount <= balance && balance <= max_amount && account.accepts_balance(balance);
}

bool BankCommands::add_client(int id, std::string name) {
    if (id <= 0 || name.empty()) {
        return false;
    }
    return store_.clients_.try_emplace(id, Client{id, std::move(name)}).second;
}

bool BankCommands::edit_client(int id, std::string name) {
    const auto client = store_.clients_.find(id);
    if (client == store_.clients_.end() || name.empty()) {
        return false;
    }
    client->second.name = std::move(name);
    return true;
}

bool BankCommands::erase_client(int id) {
    if (std::ranges::any_of(store_.accounts_, [id](const auto& entry) {
        return entry.second->client_id() == id;
    })) {
        return false;
    }
    return store_.clients_.erase(id) != 0;
}

bool BankCommands::add_account(std::unique_ptr<Account> account) {
    if (!account || account->id() <= 0 || account->name().empty() ||
        !store_.clients_.contains(account->client_id()) ||
        !valid_balance(*account, account->balance())) {
        return false;
    }
    const int id = account->id();
    return store_.accounts_.try_emplace(id, std::move(account)).second;
}

bool BankCommands::edit_account(int id, int client_id, std::string name) {
    const auto account = store_.accounts_.find(id);
    if (account == store_.accounts_.end() || !store_.clients_.contains(client_id) || name.empty()) {
        return false;
    }
    account->second->client_id_ = client_id;
    account->second->name_ = std::move(name);
    return true;
}

bool BankCommands::erase_account(int id) {
    if (store_.accounts_.erase(id) == 0) {
        return false;
    }
    std::erase_if(store_.transactions_, [id](const auto& entry) {
        return entry.second.account_id == id;
    });
    return true;
}

std::size_t BankCommands::erase_accounts(const Criterion& criterion) {
    std::set<int> ids;
    for (const auto& [id, account] : store_.accounts_) {
        if (criterion.matches(*account)) {
            ids.insert(id);
        }
    }

    if (ids.empty()) {
        return 0;
    }

    std::erase_if(store_.transactions_, [&ids](const auto& entry) {
        return ids.contains(entry.second.account_id);
    });
    for (int id : ids) {
        store_.accounts_.erase(id);
    }
    return ids.size();
}

bool BankCommands::add_transaction(int id, int account_id, Amount amount) {
    const auto account = store_.accounts_.find(account_id);
    if (id <= 0 || account == store_.accounts_.end() || !valid_amount(amount)) {
        return false;
    }

    auto& record = *account->second;
    const auto balance = record.balance() + amount;
    if (!valid_balance(record, balance) ||
        !store_.transactions_.try_emplace(id, Transaction{id, account_id, amount}).second) {
        return false;
    }
    record.balance_ = balance;
    return true;
}

bool BankCommands::edit_transaction(int id, Amount amount) {
    const auto transaction = store_.transactions_.find(id);
    if (transaction == store_.transactions_.end() || !valid_amount(amount)) {
        return false;
    }

    auto& entry = transaction->second;
    auto& account = *store_.accounts_.at(entry.account_id);
    const auto balance = account.balance() - entry.amount + amount;
    if (!valid_balance(account, balance)) {
        return false;
    }

    entry.amount = amount;
    account.balance_ = balance;
    return true;
}

bool BankCommands::erase_transaction(int id) {
    const auto transaction = store_.transactions_.find(id);
    if (transaction == store_.transactions_.end()) {
        return false;
    }

    const auto& entry = transaction->second;
    auto& account = *store_.accounts_.at(entry.account_id);
    const auto balance = account.balance() - entry.amount;
    if (!valid_balance(account, balance)) {
        return false;
    }

    store_.transactions_.erase(transaction);
    account.balance_ = balance;
    return true;
}

double AccountStats::average() const {
    return count == 0 ? 0.0 : static_cast<double>(total) / count;
}

const Client* BankQueries::find_client(int id) const {
    const auto entry = store_.clients_.find(id);
    return entry == store_.clients_.end() ? nullptr : &entry->second;
}

const Account* BankQueries::find_account(int id) const {
    const auto entry = store_.accounts_.find(id);
    return entry == store_.accounts_.end() ? nullptr : entry->second.get();
}

const Transaction* BankQueries::find_transaction(int id) const {
    const auto entry = store_.transactions_.find(id);
    return entry == store_.transactions_.end() ? nullptr : &entry->second;
}

std::vector<const Account*> BankQueries::select(const Criterion& criterion) const {
    std::vector<const Account*> result;
    for (const auto& entry : store_.accounts_) {
        if (criterion.matches(*entry.second)) {
            result.push_back(entry.second.get());
        }
    }
    return result;
}

AccountStats BankQueries::stats(const Criterion& criterion) const {
    AccountStats result;
    for (const auto& entry : store_.accounts_) {
        if (criterion.matches(*entry.second)) {
            ++result.count;
            result.total += entry.second->balance();
        }
    }
    return result;
}

std::vector<const Account*> BankQueries::top(std::size_t count) const {
    auto result = select(AllAccounts{});
    std::sort(result.begin(), result.end(), [](const Account* left, const Account* right) {
        if (left->balance() == right->balance()) {
            return left->id() < right->id();
        }
        return left->balance() > right->balance();
    });
    result.resize(std::min(count, result.size()));
    return result;
}
