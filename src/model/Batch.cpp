#include "model/Batch.h"

#include <algorithm>
#include <unordered_set>

namespace scanapp {

std::optional<std::size_t> Batch::findById(std::uint64_t id) const noexcept {
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        if (pages_[i].id == id) {
            return i;
        }
    }
    return std::nullopt;
}

std::size_t Batch::appendPage(std::filesystem::path imagePath, bool startsNewDocument) {
    return insertPage(pages_.size(), std::move(imagePath), startsNewDocument);
}

std::size_t Batch::insertPage(std::size_t index, std::filesystem::path imagePath, bool startsNewDocument) {
    const std::size_t clamped = std::min(index, pages_.size());
    Page page;
    page.id = nextId_++;
    page.imagePath = std::move(imagePath);
    page.startsNewDocument = startsNewDocument;
    page.revision = 0;

    pages_.insert(pages_.begin() + static_cast<std::ptrdiff_t>(clamped), std::move(page));
    normalizeFirstPage();
    return clamped;
}

bool Batch::replacePageImage(std::size_t index, std::filesystem::path imagePath) {
    if (index >= pages_.size()) {
        return false;
    }
    pages_[index].imagePath = std::move(imagePath);
    pages_[index].revision += 1;
    return true;
}

bool Batch::bumpRevision(std::size_t index) {
    if (index >= pages_.size()) {
        return false;
    }
    pages_[index].revision += 1;
    return true;
}

bool Batch::removePage(std::size_t index) {
    if (index >= pages_.size()) {
        return false;
    }
    const bool wasDocumentStart = pages_[index].startsNewDocument;
    pages_.erase(pages_.begin() + static_cast<std::ptrdiff_t>(index));
    if (wasDocumentStart && index < pages_.size() && index > 0) {
        pages_[index].startsNewDocument = true;
    }
    normalizeFirstPage();
    return true;
}

bool Batch::canSplitBefore(std::size_t index) const noexcept {
    return index > 0 && index < pages_.size() && !pages_[index].startsNewDocument;
}

bool Batch::canMergeWithPrevious(std::size_t index) const noexcept {
    return index > 0 && index < pages_.size() && pages_[index].startsNewDocument;
}

bool Batch::splitBefore(std::size_t index) {
    if (!canSplitBefore(index)) {
        return false;
    }
    pages_[index].startsNewDocument = true;
    return true;
}

bool Batch::mergeWithPrevious(std::size_t index) {
    if (!canMergeWithPrevious(index)) {
        return false;
    }
    pages_[index].startsNewDocument = false;
    return true;
}

bool Batch::movePage(std::size_t fromIndex, std::size_t toIndex) {
    if (fromIndex >= pages_.size() || toIndex >= pages_.size() || fromIndex == toIndex) {
        return false;
    }
    Page moved = std::move(pages_[fromIndex]);
    pages_.erase(pages_.begin() + static_cast<std::ptrdiff_t>(fromIndex));
    pages_.insert(pages_.begin() + static_cast<std::ptrdiff_t>(toIndex), std::move(moved));
    normalizeFirstPage();
    return true;
}

std::vector<DocumentGroup> Batch::documents() const {
    std::vector<DocumentGroup> result;
    if (pages_.empty()) {
        return result;
    }

    int docIndex = 0;
    DocumentGroup current;
    current.documentIndex = docIndex;

    for (std::size_t i = 0; i < pages_.size(); ++i) {
        if (i > 0 && pages_[i].startsNewDocument) {
            result.push_back(std::move(current));
            current = DocumentGroup{};
            current.documentIndex = ++docIndex;
        }
        current.pageIndices.push_back(i);
        current.pages.push_back(pages_[i]);
    }
    result.push_back(std::move(current));
    return result;
}

int Batch::documentCount() const noexcept {
    if (pages_.empty()) {
        return 0;
    }
    int count = 1;
    for (std::size_t i = 1; i < pages_.size(); ++i) {
        if (pages_[i].startsNewDocument) {
            ++count;
        }
    }
    return count;
}

int Batch::documentIndexForPage(std::size_t index) const noexcept {
    if (index >= pages_.size()) {
        return -1;
    }
    int docIndex = 0;
    for (std::size_t i = 1; i <= index; ++i) {
        if (pages_[i].startsNewDocument) {
            ++docIndex;
        }
    }
    return docIndex;
}

int Batch::pageIndexInDocument(std::size_t index) const noexcept {
    if (index >= pages_.size()) {
        return -1;
    }
    int pos = 0;
    for (std::size_t i = index; i > 0; --i) {
        if (pages_[i].startsNewDocument) {
            break;
        }
        ++pos;
    }
    return pos;
}

int Batch::documentPageCountForPage(std::size_t index) const noexcept {
    if (index >= pages_.size()) {
        return 0;
    }
    std::size_t start = index;
    while (start > 0 && !pages_[start].startsNewDocument) {
        --start;
    }
    std::size_t end = index + 1;
    while (end < pages_.size() && !pages_[end].startsNewDocument) {
        ++end;
    }
    return static_cast<int>(end - start);
}

std::optional<DocumentGroup> Batch::documentGroupForPage(std::size_t index) const {
    if (index >= pages_.size()) {
        return std::nullopt;
    }
    const int targetDoc = documentIndexForPage(index);
    auto docs = documents();
    if (targetDoc >= 0 && static_cast<std::size_t>(targetDoc) < docs.size()) {
        return docs[static_cast<std::size_t>(targetDoc)];
    }
    return std::nullopt;
}

void Batch::removePagesByIds(const std::vector<std::uint64_t>& ids) {
    if (ids.empty() || pages_.empty()) {
        return;
    }
    std::unordered_set<std::uint64_t> idSet(ids.begin(), ids.end());
    std::vector<Page> remaining;
    remaining.reserve(pages_.size());

    bool carryDocumentStart = false;
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        if (idSet.contains(pages_[i].id)) {
            if (pages_[i].startsNewDocument) {
                carryDocumentStart = true;
            }
            continue;
        }
        Page p = std::move(pages_[i]);
        if (carryDocumentStart) {
            p.startsNewDocument = true;
            carryDocumentStart = false;
        }
        remaining.push_back(std::move(p));
    }

    pages_ = std::move(remaining);
    normalizeFirstPage();
}

void Batch::clear() {
    pages_.clear();
}

void Batch::normalizeFirstPage() noexcept {
    if (!pages_.empty()) {
        pages_[0].startsNewDocument = false;
    }
}

} // namespace scanapp
