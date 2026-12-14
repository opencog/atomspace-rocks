/*
 * FILE:
 * opencog/persist/rocks/RocksStorage.h
 *
 * FUNCTION:
 * Simple RocksDB-backed persistent storage.
 *
 * HISTORY:
 * Copyright (c) 2020 Linas Vepstas <linasvepstas@gmail.com>
 *
 * LICENSE:
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License v3 as
 * published by the Free Software Foundation and including the exceptions
 * at http://opencog.org/wiki/Licenses
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program; if not, write to:
 * Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 */

#ifndef _ATOMSPACE_ROCKS_STORAGE_H
#define _ATOMSPACE_ROCKS_STORAGE_H

#include <atomic>
#include <functional>
#include <map>
#include <mutex>
#include "rocksdb/db.h"

#include <opencog/atomspace/AtomSpace.h>
#include <opencog/persist/rocks-types/atom_types.h>
#include <opencog/persist/api/StorageNode.h>

namespace opencog
{
/** \addtogroup grp_persist
 *  @{
 */

class RocksStorage : public StorageNode
{
	private:
		void init(const char *, bool read_only = false);
		std::string _uri;
		rocksdb::DB* _rfile;

		// Get the DB version string.
		std::string get_version(void);

		// True if file contains more than one atomspace.
		bool _multi_space;

		// True if opened in read-only mode.
		bool _read_only;

		// Exception due to unknown Atom type.
		bool _unknown_type;

		// The Handles are *always* AtomSpacePtr's
		std::unordered_map<Handle, const std::string> _frame_map;
		std::unordered_map<std::string, Handle> _fid_map;
		UnorderedHandleSet _top_frames;
		void updateFrameMap(const Handle&, const std::string&);
		typedef std::map<uint64_t, Handle> FramePath;
		const FramePath& getPath(const Handle&);
		void makeOrder(Handle, FramePath&);
		std::unordered_map<Handle, FramePath> _path_cache;

		std::mutex _mtx_frame;
		std::string encodeFrame(const Handle&);
		std::string writeFrame(const Handle&);
		std::string writeFrame(AtomSpace* as) {
			if (nullptr == as) return "0";
			return writeFrame(HandleCast(as));
		}
		Handle decodeFrame(const std::string&);
		Handle getFrame(const std::string&);
		bool checkFrames(void);
		void scrubFrames(void);
		HandleSeq topFrames(void);

		void convertForFrames(const Handle&);

		// unique ID's
		std::atomic_uint64_t _next_aid;
		uint64_t strtoaid(const std::string&) const;
		std::string aidtostr(uint64_t) const;
		void write_aid(void);
		std::string get_new_aid(void);

		// Issue of sid needs to be atomic.
		std::mutex _mtx_sid;

		// Stripe locks covering the value snapshot->write window in
		// storeAtom() and storeValue(), so that concurrent stores of
		// the same atom cannot clobber each other's fresh values with
		// stale snapshots.  Slot = hash(skid) & (N_STRIPES-1);
		// collisions between different atoms only over-synchronize,
		// never harm correctness.
		//
		// Each slot is padded to its own cache line: sizeof(std::mutex)
		// is 40 B on glibc, so in a plain array adjacent slots would
		// share a cache line, and threads locking neighboring slots
		// would ping-pong that line (false sharing) on every
		// acquire/release, even with zero logical contention.
		static constexpr size_t N_STRIPES = 256;
		struct alignas(64) PaddedMutex { std::mutex m; };
		PaddedMutex _mtx_stripe[N_STRIPES];

		// The stripe slot for a DB value key (skid).  Both value-write
		// sites must use this same function on the identical, full
		// skid string, so that racing stores of the same key always
		// pick the same slot.
		static size_t stripe_of(const std::string& skid)
		{
			return std::hash<std::string>{}(skid) & (N_STRIPES - 1);
		}

		// Assorted helper functions
		size_t getHeight(const Handle&);
		std::string findAtom(const Handle&);
		std::string writeAtom(const Handle&, bool = true);
		void appendToSidList(const std::string&, const std::string&);
		void remFromSidList(const std::string&, const std::string&);
		// Caller must hold the stripe lock for `skid`, and must have
		// captured the Value under that lock.
		void storeValue(const std::string& skid,
		                const ValuePtr& vp);
		void storeMissingAtom(AtomSpace*, const Handle&);
		void doRemoveAtom(const Handle&, bool recursive);

		ValuePtr getValue(const std::string&);
		Handle getAtom(const std::string&);
		Handle findAlpha(const Handle&, const std::string&, std::string&);
		void getKeysMonospace(AtomSpace*, const std::string&, const Handle&);
		void getKeysMulti(AtomSpace*, const std::string&, const Handle&);
		void loadAtoms(AtomSpace*);
		size_t loadAtomsPfx(const FramePath&,
		                    const std::string&);
		size_t loadAtomsHeight(const std::map<uint64_t, Handle>&,
		                       size_t);
		void loadAtomsAllFrames(AtomSpace*);
		void loadTypeMonospace(AtomSpace*, Type);
		void loadTypeAllFrames(AtomSpace*, Type);
		void loadInset(AtomSpace*, const std::string& ist);
		void appendToInset(const std::string&, const std::string&);
		void remFromInset(const std::string&, const std::string&);

		void removeSatom(const std::string&, const std::string&, bool, bool);
		void remIncoming(const std::string&, const std::string&,
		                 const std::string&);

		size_t count_records(const std::string&);

	public:
		RocksStorage(std::string uri);
		RocksStorage(const RocksStorage&) = delete; // disable copying
		RocksStorage& operator=(const RocksStorage&) = delete; // disable assignment
		virtual ~RocksStorage();

		void open(void);
		void open_read_only(void);
		void close(void);
		bool connected(void); // connection to DB is alive

		void create(void) {}
		void destroy(void) { kill_data(); /* TODO also delete the db */ }
		void erase(void) { kill_data(); }

		void kill_data(void); // destroy DB contents
		void print_range(const std::string&); // Debugging utility

		// AtomStorage interface
		void getAtom(const Handle&);
		Handle getLink(Type, const HandleSeq&);
		void fetchIncomingSet(AtomSpace*, const Handle&);
		void fetchIncomingByType(AtomSpace*, const Handle&, Type t);
		void storeAtom(const Handle&, bool synchronous = false);
		void removeAtom(AtomSpace*, const Handle&, bool recursive);
		void storeValue(const Handle& atom, const Handle& key);
		void updateValue(const Handle&, const Handle&, const ValuePtr&);
		void loadValue(const Handle& atom, const Handle& key);
		void loadType(AtomSpace*, Type);
		void loadAtomSpace(AtomSpace*); // Load entire contents
		void storeAtomSpace(const AtomSpace*); // Store entire contents
		HandleSeq loadFrameDAG(void);   // Load AtomSpace DAG
		void storeFrameDAG(AtomSpace*); // Store AtomSpace DAG
		void deleteFrame(AtomSpace*);   // Delete the entire frame
		void barrier(AtomSpace* = nullptr);
		std::string monitor();

		// Debugging and performance monitoring
		void print_stats(void);
		void clear_stats(void); // reset stats counters.
		void checkdb(void);
		void scrubdb(void);
};

class RocksStorageNode : public RocksStorage
{
	public:
		RocksStorageNode(Type t, const std::string&& uri) :
			RocksStorage(std::move(uri))
		{}
		RocksStorageNode(const std::string&& uri) :
			RocksStorage(std::move(uri))
		{}

		void setAtomSpace(AtomSpace* as)
		{
			// This is called with a null pointer when this
			// Atom is extracted from the AtomSpace.
			if (nullptr == as) close();
			Atom::setAtomSpace(as);
		}
		static Handle factory(const Handle&);
};

NODE_PTR_DECL(RocksStorageNode)
#define createRocksStorageNode CREATE_DECL(RocksStorageNode)

/** @}*/
} // namespace opencog

#endif // _ATOMSPACE_ROCKS_STORAGE_H
