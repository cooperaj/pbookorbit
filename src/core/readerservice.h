#pragma once

class ProgressSync;
class ReaderInstance;

namespace readerservice {

void listenForBooks(ProgressSync *sync);
int startBackground(int argc, char **argv, const ReaderInstance &instance);
void forwardLaunch(int argc, char **argv);

}
