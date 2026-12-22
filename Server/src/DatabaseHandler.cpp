#include "DatabaseHandler.h"

DatabaseHandler::DatabaseHandler(sql::Connection& connection)
    : upsertClient_(connection.prepareStatement(
          "INSERT INTO client_details (mac_address, System_Name) VALUES (?, ?) "
          "ON DUPLICATE KEY UPDATE System_Name = VALUES(System_Name)")),
      insertSample_(connection.prepareStatement(
          "INSERT INTO system_Info (mac_address, ip_address, RAM_Usage, CPU_Utilization, "
          "Idle_Time, HDD_Utilization, Network_Stats) VALUES (?, ?, ?, ?, ?, ?, ?)")) {}

void DatabaseHandler::upsertClient(const std::string& macAddr, const std::string& hostname) {
    upsertClient_->setString(1, macAddr);
    upsertClient_->setString(2, hostname);
    upsertClient_->executeUpdate();
}

void DatabaseHandler::insertSample(const SystemSample& s) {
    insertSample_->setString(1, s.macAddress);
    insertSample_->setString(2, s.ipAddress);
    insertSample_->setDouble(3, s.ram);
    insertSample_->setDouble(4, s.cpu);
    insertSample_->setString(5, s.idleTime);
    insertSample_->setDouble(6, s.hdd);
    insertSample_->setString(7, s.networkState);
    insertSample_->executeUpdate();
}
