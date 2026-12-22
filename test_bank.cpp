#include <gtest/gtest.h>
#include <limits>
#include <stdexcept>
#include "bank.h"

class BankTest : public testing::Test {
protected:
    BankStore store;
    BankCommands commands{store};
    BankQueries queries{store};

    void SetUp() override {
        ASSERT_TRUE(commands.add_client(1, "Alice"));
        ASSERT_TRUE(commands.add_client(2, "Bob"));
        ASSERT_TRUE(commands.add_account(std::make_unique<CurrentAccount>(1, 1, "Daily")));
        ASSERT_TRUE(commands.add_account(std::make_unique<SavingsAccount>(2, 1, "Savings", 500)));
        ASSERT_TRUE(commands.add_account(std::make_unique<CreditAccount>(3, 2, "Credit", 300)));
    }
};

TEST_F(BankTest, ClientCrud) {
    ASSERT_TRUE(commands.add_client(3, "Charlie"));
    EXPECT_FALSE(commands.add_client(3, "Duplicate"));
    ASSERT_TRUE(commands.edit_client(3, "Charles"));
    ASSERT_NE(queries.find_client(3), nullptr);
    EXPECT_EQ(queries.find_client(3)->name, "Charles");
    EXPECT_TRUE(commands.erase_client(3));
    EXPECT_EQ(queries.find_client(3), nullptr);
    EXPECT_FALSE(commands.erase_client(3));
}

TEST_F(BankTest, ClientWithAccountsCannotBeErased) {
    EXPECT_FALSE(commands.erase_client(1));
    EXPECT_NE(queries.find_client(1), nullptr);
    EXPECT_NE(queries.find_account(1), nullptr);
    EXPECT_NE(queries.find_account(2), nullptr);
}

TEST_F(BankTest, AccountCrud) {
    ASSERT_TRUE(commands.add_account(std::make_unique<CurrentAccount>(4, 1, "Travel")));
    EXPECT_FALSE(commands.add_account(std::make_unique<CurrentAccount>(4, 1, "Duplicate")));
    ASSERT_TRUE(commands.edit_account(4, 2, "New name"));
    const auto* account = queries.find_account(4);
    ASSERT_NE(account, nullptr);
    EXPECT_EQ(account->name(), "New name");
    EXPECT_EQ(account->client_id(), 2);
    EXPECT_EQ(account->type(), "Current");
    EXPECT_TRUE(commands.erase_account(4));
    EXPECT_EQ(queries.find_account(4), nullptr);
    EXPECT_FALSE(commands.erase_account(4));
}

TEST_F(BankTest, RejectsInvalidReferences) {
    EXPECT_FALSE(commands.add_account(std::make_unique<CurrentAccount>(4, 99, "Invalid")));
    EXPECT_FALSE(commands.edit_account(1, 99, "Invalid"));
    EXPECT_FALSE(commands.add_transaction(1, 99, 100));
    EXPECT_EQ(queries.find_account(4), nullptr);
    EXPECT_EQ(queries.find_account(1)->client_id(), 1);
    EXPECT_EQ(queries.find_transaction(1), nullptr);
}

TEST_F(BankTest, TransactionCrudUpdatesBalance) {
    ASSERT_TRUE(commands.add_transaction(1, 1, 500));
    ASSERT_NE(queries.find_transaction(1), nullptr);
    EXPECT_EQ(queries.find_transaction(1)->amount, 500);
    EXPECT_EQ(queries.find_account(1)->balance(), 500);

    ASSERT_TRUE(commands.edit_transaction(1, 700));
    EXPECT_EQ(queries.find_transaction(1)->amount, 700);
    EXPECT_EQ(queries.find_account(1)->balance(), 700);

    ASSERT_TRUE(commands.erase_transaction(1));
    EXPECT_EQ(queries.find_transaction(1), nullptr);
    EXPECT_EQ(queries.find_account(1)->balance(), 0);
    EXPECT_FALSE(commands.erase_transaction(1));
}

TEST_F(BankTest, DuplicateTransactionPreservesBothAccounts) {
    ASSERT_TRUE(commands.add_transaction(1, 1, 500));
    EXPECT_FALSE(commands.add_transaction(1, 2, 200));
    EXPECT_EQ(queries.find_transaction(1)->account_id, 1);
    EXPECT_EQ(queries.find_account(1)->balance(), 500);
    EXPECT_EQ(queries.find_account(2)->balance(), 0);
}

TEST_F(BankTest, RejectedTransactionChangesPreserveLedger) {
    ASSERT_TRUE(commands.add_transaction(1, 1, 500));
    ASSERT_TRUE(commands.add_transaction(2, 1, -300));
    EXPECT_FALSE(commands.edit_transaction(1, 200));
    EXPECT_FALSE(commands.erase_transaction(1));
    EXPECT_FALSE(commands.edit_transaction(999, 300));
    EXPECT_EQ(queries.find_transaction(1)->amount, 500);
    EXPECT_EQ(queries.find_transaction(2)->amount, -300);
    EXPECT_EQ(queries.find_account(1)->balance(), 200);
}

TEST_F(BankTest, CurrentAccountRejectsOverdraft) {
    ASSERT_TRUE(commands.add_transaction(1, 1, 100));
    EXPECT_FALSE(commands.add_transaction(2, 1, -101));
    EXPECT_EQ(queries.find_transaction(2), nullptr);
    ASSERT_TRUE(commands.add_transaction(2, 1, -100));
    EXPECT_EQ(queries.find_account(1)->balance(), 0);
}

TEST_F(BankTest, SavingsAccountComputesIncome) {
    ASSERT_TRUE(commands.add_transaction(1, 2, 20'000));
    EXPECT_EQ(queries.find_account(2)->annual_income(), 1'000);
    EXPECT_FALSE(commands.add_transaction(2, 2, -20'001));
    EXPECT_EQ(queries.find_account(2)->balance(), 20'000);
    EXPECT_EQ(queries.find_account(1)->annual_income(), 0);
}

TEST_F(BankTest, CreditAccountAllowsDebtWithinLimit) {
    ASSERT_TRUE(commands.add_transaction(1, 3, -300));
    EXPECT_FALSE(commands.add_transaction(2, 3, -1));
    EXPECT_FALSE(commands.edit_transaction(1, -301));
    EXPECT_EQ(queries.find_account(3)->balance(), -300);
    EXPECT_EQ(queries.find_transaction(1)->amount, -300);
}

TEST_F(BankTest, ValidatesMoneyAndAccountTerms) {
    EXPECT_THROW(SavingsAccount(4, 1, "Invalid", 0), std::invalid_argument);
    EXPECT_THROW(CreditAccount(4, 1, "Invalid", max_amount + 1), std::invalid_argument);
    EXPECT_FALSE(commands.add_transaction(1, 1, 0));
    EXPECT_FALSE(commands.add_transaction(1, 1, std::numeric_limits<Amount>::min()));
    ASSERT_TRUE(commands.add_transaction(1, 1, max_amount));
    EXPECT_FALSE(commands.add_transaction(2, 1, 1));
    EXPECT_EQ(queries.find_account(1)->balance(), max_amount);
}

TEST_F(BankTest, SelectsByMinimumBalance) {
    ASSERT_TRUE(commands.add_transaction(1, 1, 100));
    ASSERT_TRUE(commands.add_transaction(2, 2, 200));

    const auto accounts = queries.select(BalanceCriterion(100));
    ASSERT_EQ(accounts.size(), 2u);
    EXPECT_EQ(accounts[0]->id(), 1);
    EXPECT_EQ(accounts[1]->id(), 2);
    EXPECT_TRUE(queries.select(BalanceCriterion(201)).empty());
}

TEST_F(BankTest, SelectsByType) {
    const auto accounts = queries.select(TypeCriterion("Savings"));
    ASSERT_EQ(accounts.size(), 1u);
    EXPECT_EQ(accounts[0]->id(), 2);
    EXPECT_TRUE(queries.select(TypeCriterion("Unknown")).empty());
}

TEST_F(BankTest, CalculatesCountSumAndMean) {
    ASSERT_TRUE(commands.add_transaction(1, 1, 100));
    ASSERT_TRUE(commands.add_transaction(2, 2, 201));
    ASSERT_TRUE(commands.add_transaction(3, 3, -20));

    const auto positive = queries.stats(BalanceCriterion(1));
    EXPECT_EQ(positive.count, 2u);
    EXPECT_EQ(positive.total, 301);
    EXPECT_DOUBLE_EQ(positive.average(), 150.5);
    EXPECT_EQ(queries.stats(AllAccounts{}).total, 281);

    const auto empty = queries.stats(BalanceCriterion(500));
    EXPECT_EQ(empty.count, 0u);
    EXPECT_EQ(empty.total, 0);
    EXPECT_DOUBLE_EQ(empty.average(), 0.0);
}

TEST_F(BankTest, TopOrdersByBalanceThenId) {
    ASSERT_TRUE(commands.add_transaction(1, 1, 100));
    ASSERT_TRUE(commands.add_transaction(2, 2, 100));
    ASSERT_TRUE(commands.add_transaction(3, 3, 200));

    const auto accounts = queries.top(2);
    ASSERT_EQ(accounts.size(), 2u);
    EXPECT_EQ(accounts[0]->id(), 3);
    EXPECT_EQ(accounts[1]->id(), 1);
    EXPECT_EQ(queries.top(99).size(), 3u);
    EXPECT_TRUE(queries.top(0).empty());
}

TEST_F(BankTest, AccountDeletionRemovesItsTransactions) {
    ASSERT_TRUE(commands.add_transaction(1, 1, 100));
    ASSERT_TRUE(commands.add_transaction(2, 2, 200));
    ASSERT_TRUE(commands.erase_account(1));
    EXPECT_EQ(queries.find_transaction(1), nullptr);
    EXPECT_NE(queries.find_transaction(2), nullptr);
}

TEST_F(BankTest, ConditionalDeletionPreservesUnmatchedRecords) {
    ASSERT_TRUE(commands.add_transaction(1, 1, 100));
    ASSERT_TRUE(commands.add_transaction(2, 2, 200));
    ASSERT_TRUE(commands.add_transaction(3, 3, -100));

    EXPECT_EQ(commands.erase_accounts(BalanceCriterion(100)), 2u);
    EXPECT_EQ(commands.erase_accounts(BalanceCriterion(100)), 0u);
    EXPECT_EQ(queries.find_account(1), nullptr);
    EXPECT_EQ(queries.find_account(2), nullptr);
    EXPECT_EQ(queries.find_transaction(1), nullptr);
    EXPECT_EQ(queries.find_transaction(2), nullptr);
    EXPECT_NE(queries.find_transaction(3), nullptr);
    EXPECT_TRUE(commands.erase_client(1));
}

class LimitedAccount : public Account {
public:
    using Account::Account;
    std::string_view type() const override { return "Limited"; }
    bool accepts_balance(Amount balance) const override {
        return 0 <= balance && balance <= 50;
    }
};

class ClientCriterion : public Criterion {
    int id_;

public:
    explicit ClientCriterion(int id) : id_(id) {}
    bool matches(const Account& account) const override {
        return account.client_id() == id_;
    }
};

TEST_F(BankTest, AcceptsNewAccountAndCriterionClasses) {
    ASSERT_TRUE(commands.add_account(std::make_unique<LimitedAccount>(4, 2, "Test")));
    EXPECT_FALSE(commands.add_transaction(1, 4, 51));
    ASSERT_TRUE(commands.add_transaction(1, 4, 50));

    const auto selected = queries.select(ClientCriterion(2));
    ASSERT_EQ(selected.size(), 2u);
    EXPECT_EQ(selected.back()->type(), "Limited");
    EXPECT_EQ(selected.back()->balance(), 50);
    ASSERT_EQ(queries.select(TypeCriterion("Limited")).size(), 1u);
}
