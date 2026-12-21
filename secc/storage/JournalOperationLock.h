#ifndef JOURNALOPERATIONLOCK_H
#define JOURNALOPERATIONLOCK_H

#include <QLockFile>

class JournalOperationLock {
public:
    JournalOperationLock() : file("journal-operation.lock") {
        file.setStaleLockTime(0);
    }
    bool acquire() {
        return file.lock();
    }

private:
    QLockFile file;
};

#endif // JOURNALOPERATIONLOCK_H
