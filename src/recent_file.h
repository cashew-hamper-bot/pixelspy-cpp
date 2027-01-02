#pragma once
// Mirror of python vmg/recent_file.py.  QSettings identity set in
// main (org rotatingpenguin.com, app vimage), key "recent_files",
// so the list is shared with python PixelSpy.
#include <QAction>
#include <QFile>
#include <QMenu>
#include <QMessageBox>
#include <QObject>
#include <QSettings>
#include <QStringList>
#include <functional>
#include <vector>

class RecentFileList : public QObject {
    Q_OBJECT
public:
    RecentFileList(std::function<void(const QString&)> open_slot,
                   const QString& settings_key, QMenu* menu,
                   int max_items = 15)
        : open_slot_(std::move(open_slot)),
          settings_key_(settings_key), menu_(menu),
          max_items_(max_items) {
        QSettings settings;
        for (const QString& name :
             settings.value(settings_key_).toStringList())
            list_.push_back(name);
        update_menu();
    }
    void add_file(const QString& file_name) {
        if (!list_.empty() && list_[0] == file_name) return;
        list_.erase(std::remove(list_.begin(), list_.end(),
                                file_name), list_.end());
        list_.insert(list_.begin(), file_name);
        if (int(list_.size()) > max_items_)
            list_.resize(max_items_);
        save();
        update_menu();
    }
private:
    void save() {
        QSettings settings;
        settings.setValue(settings_key_,
            QStringList(list_.begin(), list_.end()));
    }
    void on_triggered(const QString& file_name) {
        if (QFile::exists(file_name)) {
            open_slot_(file_name);
        } else {
            list_.erase(std::remove(list_.begin(), list_.end(),
                                    file_name), list_.end());
            save();
            update_menu();
            QMessageBox::warning(menu_, "File not found",
                QString("File not found '%1'").arg(file_name));
        }
    }
    void update_menu() {
        if (!list_.empty()) {
            menu_->clear();
            for (const QString& name : list_) {
                QAction* a = menu_->addAction(name);
                connect(a, &QAction::triggered, this,
                        [this, name] { on_triggered(name); });
            }
            menu_->menuAction()->setVisible(true);
        } else {
            menu_->menuAction()->setVisible(false);
        }
    }
    std::function<void(const QString&)> open_slot_;
    QString settings_key_;
    QMenu* menu_;
    int max_items_;
    std::vector<QString> list_;
};
