// Modalis - Mono-Notenstapel mit "Last Note Priority".
// Merkt sich gehaltene Tasten in der Reihenfolge des Anschlags.
// Die zuletzt gedrueckte Taste klingt. Laesst man sie los, klingt wieder
// die zuvor gedrueckte (falls noch gehalten).

#pragma once

namespace modalis {

class NoteStack {
 public:
  static constexpr int kCapacity = 16;

  void Clear() { size_ = 0; }
  bool empty() const { return size_ == 0; }
  int size() const { return size_; }
  int top() const { return size_ ? notes_[size_ - 1] : -1; }

  void Push(int note) {
    Remove(note);  // gleiche Taste nicht doppelt
    if (size_ == kCapacity) {
      // Voll: aelteste Note vergessen.
      for (int i = 1; i < size_; ++i) notes_[i - 1] = notes_[i];
      --size_;
    }
    notes_[size_++] = note;
  }

  void Remove(int note) {
    int j = 0;
    for (int i = 0; i < size_; ++i) {
      if (notes_[i] != note) notes_[j++] = notes_[i];
    }
    size_ = j;
  }

 private:
  int notes_[kCapacity] = {};
  int size_ = 0;
};

}  // namespace modalis
