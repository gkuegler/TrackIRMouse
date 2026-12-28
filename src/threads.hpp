#pragma once

#include <wx/thread.h>

#include <memory>
#include <thread>

#include "handlers.hpp"
#include "settings/settings.hpp"
#include "trackers.hpp"
#include "windows-wrapper.hpp"

class MainWindow;

// class Thread : std::thread
//{
// public:
//   wxCriticalSection lock;
//   Thread() {};
// };

class ThreadHeadTracking : public wxThread
{
public:
  std::shared_ptr<trackers::TrackIR> tracker;
  std::shared_ptr<handlers::MouseHandler> handler_;

private:
  ThreadHeadTracking** self;
  wxCriticalSection* lock;
  HWND hWnd;
  Settings settings;

public:
  ThreadHeadTracking(ThreadHeadTracking** self, wxCriticalSection* lock, HWND hWnd, Settings s);
  ~ThreadHeadTracking();
  ExitCode Entry();
  wxThreadError Delete(ExitCode* rc = NULL, wxThreadWait waitMode = wxTHREAD_WAIT_DEFAULT);
};

class ThreadPipeServer : public wxThread
{
public:
  MainWindow* p_window_handler_ = nullptr;
  std::string server_name_ = "LoremIpsum";

  ThreadPipeServer(MainWindow* window_handler, std::string name);
  ~ThreadPipeServer();
  ExitCode Entry();
};

template<typename T>
void
GracefullyDeleteThreadAndWait(T*& thread, wxCriticalSection& cs)
{
  // Threads run in detached mode by default.
  // The thread is responsible for setting '*thread' to 'nullptr' in its
  // destructor.

  // A flag is used because we have to enter the mutex to
  // stop the thread and then leave the mutex to allow it to stop.
  bool thread_was_alive = false;

  { // enter critical section
    wxCriticalSectionLocker enter(cs);
    if (thread) {
      thread->Delete();
      thread_was_alive = true;
    }
  } // leave critical section

  // Allow thread a timeout to gracefully exit.
  if (thread_was_alive) {

    // A crude one second timeout.
    constexpr const int time_cs = 100; // in centi-seconds
    int i = 0;
    for (; i < 100; i++) {
      Sleep(8);
      wxCriticalSectionLocker enter(cs);
      if (thread == NULL) {
        break;
      }
    }
    if (i == time_cs) {
      spdlog::error("Thread not stoped gracefully within timeout. Thread may still be "
                    "running and not responsive. Attempting to kill thread.");
    }
    wxCriticalSectionLocker enter(cs);
    if (thread) {
      thread->Kill();
    }
  }
};
