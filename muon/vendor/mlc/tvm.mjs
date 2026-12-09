(function (global, factory) {
    typeof exports === 'object' && typeof module !== 'undefined' ? factory(exports) :
    typeof define === 'function' && define.amd ? define(['exports'], factory) :
    (global = typeof globalThis !== 'undefined' ? globalThis : global || self, factory(global.tvmjs = {}));
})(this, (function (exports) { 'use strict';

    /******************************************************************************
    Copyright (c) Microsoft Corporation.

    Permission to use, copy, modify, and/or distribute this software for any
    purpose with or without fee is hereby granted.

    THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES WITH
    REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF MERCHANTABILITY
    AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY SPECIAL, DIRECT,
    INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES WHATSOEVER RESULTING FROM
    LOSS OF USE, DATA OR PROFITS, WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR
    OTHER TORTIOUS ACTION, ARISING OUT OF OR IN CONNECTION WITH THE USE OR
    PERFORMANCE OF THIS SOFTWARE.
    ***************************************************************************** */
    /* global Reflect, Promise, SuppressedError, Symbol, Iterator */


    function __awaiter(thisArg, _arguments, P, generator) {
        function adopt(value) { return value instanceof P ? value : new P(function (resolve) { resolve(value); }); }
        return new (P || (P = Promise))(function (resolve, reject) {
            function fulfilled(value) { try { step(generator.next(value)); } catch (e) { reject(e); } }
            function rejected(value) { try { step(generator["throw"](value)); } catch (e) { reject(e); } }
            function step(result) { result.done ? resolve(result.value) : adopt(result.value).then(fulfilled, rejected); }
            step((generator = generator.apply(thisArg, _arguments || [])).next());
        });
    }

    typeof SuppressedError === "function" ? SuppressedError : function (error, suppressed, message) {
        var e = new Error(message);
        return e.name = "SuppressedError", e.error = error, e.suppressed = suppressed, e;
    };

    /*
     * Licensed to the Apache Software Foundation (ASF) under one
     * or more contributor license agreements.  See the NOTICE file
     * distributed with this work for additional information
     * regarding copyright ownership.  The ASF licenses this file
     * to you under the Apache License, Version 2.0 (the
     * "License"); you may not use this file except in compliance
     * with the License.  You may obtain a copy of the License at
     *
     *   http://www.apache.org/licenses/LICENSE-2.0
     *
     * Unless required by applicable law or agreed to in writing,
     * software distributed under the License is distributed on an
     * "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY
     * KIND, either express or implied.  See the License for the
     * specific language governing permissions and limitations
     * under the License.
     */
    /**
     * Check if value is a promise type
     *
     * @param value The input value
     * @returns Whether value is promise
     */
    function isPromise(value) {
        return value !== undefined && (typeof value == "object" || typeof value == "function") && typeof value.then == "function";
    }
    /**
     * Convert string to Uint8array.
     * @param str The string.
     * @returns The corresponding Uint8Array.
     */
    function StringToUint8Array(str) {
        const arr = new TextEncoder().encode(str);
        const resArr = new Uint8Array(arr.length + 1);
        for (let i = 0; i < arr.length; ++i) {
            resArr[i] = arr[i];
        }
        resArr[arr.length] = 0;
        return resArr;
    }
    /**
     * Convert Uint8array to string.
     * @param array The array.
     * @returns The corresponding string.
     */
    function Uint8ArrayToString(arr) {
        const ret = [];
        for (const ch of arr) {
            ret.push(String.fromCharCode(ch));
        }
        return ret.join("");
    }
    /**
     * Internal assert helper
     * @param condition The condition to fail.
     * @param msg The message.
     */
    function assert(condition, msg) {
        if (!condition) {
            throw new Error("AssertError:" + (msg || ""));
        }
    }
    /**
     * Get the path to the wasm library in nodejs.
     * @return The wasm path.
     */
    function wasmPath() {
        return __dirname + "/wasm";
    }
    class LinearCongruentialGenerator {
        /**
         * Set modulus, multiplier, and increment. Initialize `rand_state` according to `Date.now()`.
         */
        constructor() {
            this.modulus = 2147483647; // 2^31 - 1
            this.multiplier = 48271; // between 2^15 and 2^16
            this.increment = 0;
            this.setSeed(Date.now());
        }
        /**
         * Sets `rand_state` after normalized with `modulus` to ensure that it is within range.
         * @param seed Any integer. Used to set `rand_state` after normalized with `modulus`.
         *
         * Postcondition: pass `checkRandState()`, i.e. rand_state > 0 and is an integer.
         */
        setSeed(seed) {
            if (!Number.isInteger(seed)) {
                throw new Error("Seed should be an integer.");
            }
            this.rand_state = seed % this.modulus;
            if (this.rand_state == 0) {
                this.rand_state = 1;
            }
            this.checkRandState();
        }
        /**
         * Get the current generator state for deterministic restoration.
         */
        getState() {
            return this.rand_state;
        }
        /**
         * Restore a state returned by `getState()`.
         */
        setState(state) {
            if (!Number.isInteger(state)) {
                throw new Error("RNG state should be an integer.");
            }
            if (state <= 0 || state >= this.modulus) {
                throw new Error(`RNG state should be an integer in (0, ${this.modulus}).`);
            }
            this.rand_state = state;
        }
        /**
         * Generate the next integer in the range (0, this.modulus) non-inclusive, updating `rand_state`.
         *
         * Postcondition: pass `checkRandState()`, i.e. rand_state > 0 and is an integer.
         */
        nextInt() {
            // `intermediate` is always < 2^48, hence less than `Number.MAX_SAFE_INTEGER` due to the
            // invariants as commented in the constructor.
            const intermediate = this.multiplier * this.rand_state + this.increment;
            this.rand_state = intermediate % this.modulus;
            this.checkRandState();
            return this.rand_state;
        }
        /**
         * Generates random float between (0, 1) non-inclusive, updating `rand_state`.
         *
         * Postcondition: pass `checkRandState()`, i.e. rand_state > 0 and is an integer.
         */
        randomFloat() {
            return this.nextInt() / this.modulus;
        }
        checkRandState() {
            if (this.rand_state <= 0) {
                throw new Error("Random state is unexpectedly not strictly positive.");
            }
            if (!Number.isInteger(this.rand_state)) {
                throw new Error("Random state is unexpectedly not an integer.");
            }
        }
    }

    const CALL_STACK_CACHE_LIMIT_BYTES = 64 * 1024;
    // TVMWasmAllocSpace takes a signed int and rounds `(size + 7) / 8` in C++.
    // Keep the input at the largest aligned value that cannot overflow that sum.
    const MAX_WASM_ALLOCATION_BYTES = 0x7ffffff8;
    class WasmAllocation {
        constructor(ptr, freeSpace) {
            this.ptr = ptr;
            this.freeSpace = freeSpace;
        }
        dispose() {
            if (this.ptr !== 0) {
                this.freeSpace(this.ptr);
                this.ptr = 0;
            }
        }
    }
    /**
     * Wasm Memory wrapper to perform JS side raw memory access.
     */
    class Memory {
        constructor(memory) {
            this.wasm32 = true;
            this.memory = memory;
            this.buffer = this.memory.buffer;
            this.viewU8 = new Uint8Array(this.buffer);
            this.viewU16 = new Uint16Array(this.buffer);
            this.viewI32 = new Int32Array(this.buffer);
            this.viewU32 = new Uint32Array(this.buffer);
            this.viewF32 = new Float32Array(this.buffer);
            this.viewF64 = new Float64Array(this.buffer);
        }
        loadU8(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            return this.viewU8[ptr >> 0];
        }
        loadU16(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            return this.viewU16[ptr >> 1];
        }
        loadU32(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            return this.viewU32[ptr >> 2];
        }
        loadI32(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            return this.viewI32[ptr >> 2];
        }
        loadI64(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            const base = ptr >> 2;
            // assumes little endian, for now truncate high.
            return this.viewI32[base];
        }
        loadU64(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            // WebAssembly is little-endian. Reject values JavaScript cannot represent exactly.
            const base = ptr >> 2;
            const value = this.viewU32[base] + this.viewU32[base + 1] * 0x100000000;
            if (!Number.isSafeInteger(value)) {
                throw new Error("Cannot represent uint64 value as a JavaScript number");
            }
            return value;
        }
        loadF32(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            return this.viewF32[ptr >> 2];
        }
        loadF64(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            return this.viewF64[ptr >> 3];
        }
        loadPointer(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            if (this.wasm32) {
                return this.loadU32(ptr);
            }
            else {
                return this.loadI64(ptr);
            }
        }
        loadUSize(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            if (this.wasm32) {
                return this.loadU32(ptr);
            }
            else {
                return this.loadI64(ptr);
            }
        }
        sizeofPtr() {
            return this.wasm32 ? 4 /* SizeOf.I32 */ : 8 /* SizeOf.I64 */;
        }
        /**
         * Load raw bytes from ptr.
         * @param ptr The head address
         * @param numBytes The number
         */
        loadRawBytes(ptr, numBytes) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            const result = new Uint8Array(numBytes);
            result.set(this.viewU8.subarray(ptr, ptr + numBytes));
            return result;
        }
        /**
         * Return a borrowed view of raw bytes in Wasm memory.
         *
         * The returned view aliases the current WebAssembly.Memory buffer and must
         * not be retained across a call that can grow the memory.
         *
         * @param ptr The head address.
         * @param numBytes The number of bytes.
         */
        viewRawBytes(ptr, numBytes) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            if (!Number.isSafeInteger(ptr) || ptr < 0) {
                throw new Error(`Invalid Wasm memory pointer: ${ptr}`);
            }
            if (!Number.isSafeInteger(numBytes) || numBytes < 0) {
                throw new Error(`Invalid Wasm memory byte length: ${numBytes}`);
            }
            const end = ptr + numBytes;
            if (!Number.isSafeInteger(end) || end > this.viewU8.byteLength) {
                throw new Error(`Wasm memory range [${ptr}, ${end}) exceeds memory size ` +
                    `${this.viewU8.byteLength}`);
            }
            return this.viewU8.subarray(ptr, end);
        }
        /**
         * Load null-terminated C-string from ptr.
         * @param ptr The head address
         */
        loadCString(ptr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            // NOTE: the views are still valid for read.
            const ret = [];
            let ch = 1;
            while (ch != 0) {
                ch = this.viewU8[ptr];
                if (ch != 0) {
                    ret.push(String.fromCharCode(ch));
                }
                ++ptr;
            }
            return ret.join("");
        }
        /**
         * Store raw bytes to the ptr.
         * @param ptr The head address.
         * @param bytes The bytes content.
         */
        storeRawBytes(ptr, bytes) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            this.viewU8.set(bytes, ptr);
        }
        // the following functions are related to TVM FFI
        /**
         * Load the object type index from the object handle.
         * @param objectHandle The handle of the object.
         * @returns The object type index.
         */
        loadObjectTypeIndex(objectHandle) {
            // The object layout is [ref_counter (i64), type_index (i32), ...].
            return this.loadI32(objectHandle + 8 /* SizeOf.I64 */);
        }
        /**
         * Load the type key from the type info pointer.
         * @param typeInfoPtr The pointer to the type info.
         * @returns The type key.
         */
        loadTypeInfoTypeKey(typeInfoPtr) {
            const typeKeyPtr = typeInfoPtr + 2 * 4 /* SizeOf.I32 */;
            return this.loadByteArrayAsString(typeKeyPtr);
        }
        /**
         * Load small string from value pointer.
         * @param ffiAnyPtr The pointer to the value.
         * @returns The small string.
         */
        loadSmallStr(ffiAnyPtr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            const sizePtr = ffiAnyPtr + 4 /* SizeOf.I32 */;
            const length = this.loadU32(sizePtr);
            const dataPtr = ffiAnyPtr + 4 /* SizeOf.I32 */ + 4 /* SizeOf.I32 */;
            const ret = [];
            for (let i = 0; i < length; i++) {
                ret.push(String.fromCharCode(this.viewU8[dataPtr + i]));
            }
            return ret.join("");
        }
        /**
         * Load small bytes from value pointer.
         * @param ffiAnyPtr
         */
        loadSmallBytes(ffiAnyPtr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            const sizePtr = ffiAnyPtr + 4 /* SizeOf.I32 */;
            const length = this.loadU32(sizePtr);
            const dataPtr = ffiAnyPtr + 4 /* SizeOf.I32 */ + 4 /* SizeOf.I32 */;
            const result = new Uint8Array(length);
            result.set(this.viewU8.subarray(dataPtr, dataPtr + length));
            return result;
        }
        /**
         * Load bytearray as string from ptr.
         * @param byteArrayPtr The head address of the bytearray.
         */
        loadByteArrayAsString(byteArrayPtr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            const ptr = this.loadPointer(byteArrayPtr);
            const length = this.loadUSize(byteArrayPtr + this.sizeofPtr());
            // NOTE: the views are still valid for read.
            const ret = [];
            for (let i = 0; i < length; i++) {
                ret.push(String.fromCharCode(this.viewU8[ptr + i]));
            }
            return ret.join("");
        }
        /**
         * Load bytearray as bytes from ptr.
         * @param byteArrayPtr The head address of the bytearray.
         */
        loadByteArrayAsBytes(byteArrayPtr) {
            if (this.buffer != this.memory.buffer) {
                this.updateViews();
            }
            const ptr = this.loadPointer(byteArrayPtr);
            const length = this.loadUSize(byteArrayPtr + this.sizeofPtr());
            const result = new Uint8Array(length);
            result.set(this.viewU8.subarray(ptr, ptr + length));
            return result;
        }
        // private functions
        /**
         * Update memory view after the memory growth.
         */
        updateViews() {
            this.buffer = this.memory.buffer;
            this.viewU8 = new Uint8Array(this.buffer);
            this.viewU16 = new Uint16Array(this.buffer);
            this.viewI32 = new Int32Array(this.buffer);
            this.viewU32 = new Uint32Array(this.buffer);
            this.viewF32 = new Float32Array(this.buffer);
            this.viewF64 = new Float64Array(this.buffer);
        }
    }
    /**
     * Auxiliary call stack for the FFI calls.
     *
     * Lifecyle of a call stack.
     * - Calls into allocXX to allocate space, mixed with storeXXX to store data.
     * - Calls into ptrFromOffset, no further allocation(as ptrFromOffset can change),
     *   can still call into storeXX
     * - Calls into commitToWasmMemory once.
     * - reset.
     */
    class CachedCallStack {
        constructor(memory, allocSpace, freeSpace) {
            /** List of temporay arguments that can be disposed during reset. */
            this.tempArgs = [];
            this.stackTop = 0;
            this.basePtr = 0;
            this.addressToSetTargetValue = [];
            const initCallStackSize = 128;
            this.memory = memory;
            this.cAllocSpace = allocSpace;
            this.cFreeSpace = freeSpace;
            this.buffer = new ArrayBuffer(initCallStackSize);
            this.basePtr = this.cAllocSpace(initCallStackSize);
            if (this.basePtr === 0) {
                throw new Error(`Cannot allocate ${initCallStackSize} bytes in Wasm memory`);
            }
            this.viewU8 = new Uint8Array(this.buffer);
            this.viewI32 = new Int32Array(this.buffer);
            this.viewU32 = new Uint32Array(this.buffer);
            this.viewF64 = new Float64Array(this.buffer);
            this.updateViews();
        }
        dispose() {
            this.reset();
            if (this.basePtr != 0) {
                this.cFreeSpace(this.basePtr);
                this.basePtr = 0;
            }
        }
        /**
         * Rest the call stack so that it can be reused again.
         */
        reset() {
            this.stackTop = 0;
            this.addressToSetTargetValue.length = 0;
            while (this.tempArgs.length != 0) {
                this.tempArgs.pop().dispose();
            }
        }
        /**
         * Commit all the cached data to WasmMemory.
         * This function can only be called once.
         * No further store function should be called.
         *
         * @param nbytes Number of bytes to be stored.
         */
        commitToWasmMemory(nbytes = this.stackTop) {
            // commit all pointer values.
            while (this.addressToSetTargetValue.length != 0) {
                const [targetOffset, valueOffset] = this.addressToSetTargetValue.pop();
                this.storePtr(targetOffset, this.ptrFromOffset(valueOffset));
            }
            this.memory.storeRawBytes(this.basePtr, this.viewU8.subarray(0, nbytes));
        }
        /**
         * Allocate space by number of bytes
         * @param nbytes Number of bytes.
          * Note: This function always allocate space that aligns to 64bit.
         */
        allocRawBytes(nbytes) {
            // always aligns to 64bit
            nbytes = this.alignToEight(nbytes);
            const requiredSize = this.checkedAdd(this.stackTop, nbytes);
            if (requiredSize > this.buffer.byteLength) {
                const doubledSize = Math.min(this.buffer.byteLength * 2, MAX_WASM_ALLOCATION_BYTES);
                let newSize = Math.max(doubledSize, requiredSize);
                if (this.buffer.byteLength < CALL_STACK_CACHE_LIMIT_BYTES &&
                    requiredSize <= CALL_STACK_CACHE_LIMIT_BYTES) {
                    newSize = Math.min(newSize, CALL_STACK_CACHE_LIMIT_BYTES);
                }
                else if (this.buffer.byteLength <= CALL_STACK_CACHE_LIMIT_BYTES &&
                    requiredSize > CALL_STACK_CACHE_LIMIT_BYTES) {
                    // Headers and non-byte arguments may cross the soft cache cap. Grow
                    // only to the requested size instead of doubling past the cap.
                    newSize = requiredSize;
                }
                const newBuffer = new ArrayBuffer(newSize);
                new Uint8Array(newBuffer).set(this.viewU8);
                const newBasePtr = this.cAllocSpace(newSize);
                if (newBasePtr === 0) {
                    throw new Error(`Cannot allocate ${newSize} bytes in Wasm memory`);
                }
                this.cFreeSpace(this.basePtr);
                this.basePtr = newBasePtr;
                this.buffer = newBuffer;
                this.updateViews();
            }
            const retOffset = this.stackTop;
            this.stackTop = requiredSize;
            return retOffset;
        }
        /**
         * Allocate space for pointers.
         * @param count Number of pointers.
         * @returns The allocated pointer array.
         */
        allocPtrArray(count) {
            return this.allocRawBytes(this.memory.sizeofPtr() * count);
        }
        /**
         * Get the real pointer from offset values.
         * Note that the returned value becomes obsolete if alloc is called on the stack.
         * @param offset The allocated offset.
         */
        ptrFromOffset(offset) {
            return this.basePtr + offset;
        }
        // Store APIs
        storePtr(offset, value) {
            if (this.memory.wasm32) {
                this.storeU32(offset, value);
            }
            else {
                this.storeI64(offset, value);
            }
        }
        storeUSize(offset, value) {
            if (this.memory.wasm32) {
                this.storeU32(offset, value);
            }
            else {
                this.storeI64(offset, value);
            }
        }
        storeI32(offset, value) {
            this.viewI32[offset >> 2] = value;
        }
        storeU32(offset, value) {
            this.viewU32[offset >> 2] = value;
        }
        storeI64(offset, value) {
            // For now, just store as 32bit
            // NOTE: wasm always uses little endian.
            const low = value & 0xffffffff;
            const base = offset >> 2;
            this.viewI32[base] = low;
            // sign extend
            this.viewI32[base + 1] = value < 0 ? -1 : 0;
        }
        storeF64(offset, value) {
            this.viewF64[offset >> 3] = value;
        }
        storeRawBytes(offset, bytes) {
            this.viewU8.set(bytes, offset);
        }
        /**
         * Allocate a byte array for a string and return the offset of the byte array.
         * @param data The string to allocate.
         * @returns The offset of the byte array.
         */
        allocByteArrayForString(data) {
            const dataUint8 = StringToUint8Array(data);
            // Note: size of size_t equals sizeof ptr.
            const headerOffset = this.allocRawBytes(this.memory.sizeofPtr() * 2);
            const dataOffset = this.allocRawBytes(dataUint8.length);
            this.storeUSize(headerOffset + this.memory.sizeofPtr(), data.length);
            this.storeRawBytes(dataOffset, dataUint8);
            this.addressToSetTargetValue.push([headerOffset, dataOffset]);
            return headerOffset;
        }
        /**
         * Allocate then set C-String pointer to the offset.
         * This function will call into allocBytes to allocate necessary data.
         * The address won't be set immediately(because the possible change of basePtr)
         * and will be filled when we commit the data.
         *
         * @param offset The offset to set ot data pointer.
         * @param data The string content.
         */
        allocThenSetArgString(offset, data) {
            const dataUint8 = StringToUint8Array(data);
            const strOffset = this.allocRawBytes(dataUint8.length);
            this.storeRawBytes(strOffset, dataUint8);
            this.addressToSetTargetValue.push([offset, strOffset]);
        }
        /**
         * Allocate then set the argument location with a TVMByteArray.
         * Allocate new temporary space for bytes.
         *
         * @param offset The offset to set ot data pointer.
         * @param data The string content.
         */
        allocThenSetArgBytes(offset, data, wasmSource) {
            var _a;
            if (wasmSource === undefined && data.buffer === this.memory.memory.buffer) {
                wasmSource = {
                    buffer: data.buffer,
                    byteOffset: data.byteOffset,
                    byteLength: data.byteLength,
                };
            }
            // Note: size of size_t equals sizeof ptr.
            const dataLength = (_a = wasmSource === null || wasmSource === void 0 ? void 0 : wasmSource.byteLength) !== null && _a !== void 0 ? _a : data.length;
            const headerSize = this.alignToEight(this.memory.sizeofPtr() * 2);
            const inlineDataSize = this.alignToEight(dataLength);
            const cacheSizeWithHeader = this.checkedAdd(this.stackTop, headerSize);
            const keepDataInline = cacheSizeWithHeader <= CALL_STACK_CACHE_LIMIT_BYTES &&
                inlineDataSize <= CALL_STACK_CACHE_LIMIT_BYTES - cacheSizeWithHeader;
            const headerOffset = this.allocRawBytes(this.memory.sizeofPtr() * 2);
            this.storeUSize(headerOffset + this.memory.sizeofPtr(), dataLength);
            this.addressToSetTargetValue.push([offset, headerOffset]);
            if (keepDataInline) {
                const dataOffset = this.allocRawBytes(dataLength);
                this.storeRawBytes(dataOffset, this.resolveByteSource(data, wasmSource));
                this.addressToSetTargetValue.push([headerOffset, dataOffset]);
            }
            else {
                const dataPtr = dataLength === 0 ? 0 : this.allocTransientBytes(data, wasmSource);
                this.storePtr(headerOffset, dataPtr);
            }
        }
        /** Allocate bytes directly in Wasm memory for the duration of one FFI call. */
        allocTransientBytes(data, wasmSource) {
            var _a;
            const dataLength = (_a = wasmSource === null || wasmSource === void 0 ? void 0 : wasmSource.byteLength) !== null && _a !== void 0 ? _a : data.length;
            this.checkAllocationSize(dataLength);
            const dataPtr = this.cAllocSpace(dataLength);
            if (dataPtr === 0) {
                throw new Error(`Cannot allocate ${dataLength} bytes in Wasm memory`);
            }
            const allocation = new WasmAllocation(dataPtr, this.cFreeSpace);
            this.tempArgs.push(allocation);
            try {
                this.memory.storeRawBytes(dataPtr, this.resolveByteSource(data, wasmSource));
            }
            catch (err) {
                this.tempArgs.pop();
                allocation.dispose();
                throw err;
            }
            return dataPtr;
        }
        resolveByteSource(data, wasmSource) {
            if (wasmSource !== undefined && wasmSource.buffer !== this.memory.memory.buffer) {
                return new Uint8Array(this.memory.memory.buffer, wasmSource.byteOffset, wasmSource.byteLength);
            }
            return data;
        }
        alignToEight(nbytes) {
            this.checkAllocationSize(nbytes);
            const remainder = nbytes % 8;
            const aligned = remainder === 0 ? nbytes : nbytes + 8 - remainder;
            this.checkAllocationSize(aligned);
            return aligned;
        }
        checkedAdd(lhs, rhs) {
            const result = lhs + rhs;
            this.checkAllocationSize(result);
            return result;
        }
        checkAllocationSize(nbytes) {
            if (!Number.isSafeInteger(nbytes) || nbytes < 0 || nbytes > MAX_WASM_ALLOCATION_BYTES) {
                throw new RangeError(`Wasm allocation size must be an integer between 0 and ${MAX_WASM_ALLOCATION_BYTES}, ` +
                    `but received ${nbytes}`);
            }
        }
        /**
         * Update internal cache views.
         */
        updateViews() {
            this.viewU8 = new Uint8Array(this.buffer);
            this.viewI32 = new Int32Array(this.buffer);
            this.viewU32 = new Uint32Array(this.buffer);
            this.viewF64 = new Float64Array(this.buffer);
        }
    }

    /**
     * Detect library provider from the importObject.
     *
     * @param importObject The import object.
     */
    function detectLibraryProvider(importObject) {
        if (importObject["wasmLibraryProvider"] &&
            importObject["wasmLibraryProvider"]["start"] &&
            importObject["wasmLibraryProvider"]["imports"] !== undefined) {
            const item = importObject;
            // create provider so that we capture imports in the provider.
            return {
                imports: item.wasmLibraryProvider.imports,
                start: (inst) => {
                    item.wasmLibraryProvider.start(inst);
                },
            };
        }
        else if (importObject["imports"] && importObject["start"] !== undefined) {
            return importObject;
        }
        else if (importObject["wasiImport"] && importObject["start"] !== undefined) {
            // WASI
            return {
                imports: {
                    "wasi_snapshot_preview1": importObject["wasiImport"],
                },
                start: (inst) => {
                    importObject["start"](inst);
                }
            };
        }
        else {
            return undefined;
        }
    }
    /**
     * Environment to impelement most of the JS library functions.
     */
    class Environment {
        constructor(importObject = {}, logger = console.log) {
            /**
             * Maintains a table of FTVMWasmPackedCFunc that the C part
             * can call via TVMWasmPackedCFunc.
             *
             * We maintain a separate table so that we can have un-limited amount
             * of functions that do not maps to the address space.
             */
            this.packedCFuncTable = [
                undefined,
            ];
            /**
             * Free table index that can be recycled.
             */
            this.packedCFuncTableFreeId = [];
            this.logger = logger;
            this.libProvider = detectLibraryProvider(importObject);
            // get imports from the provider
            if (this.libProvider !== undefined) {
                this.imports = this.libProvider.imports;
            }
            else {
                this.imports = importObject;
            }
            // update with more functions
            this.imports.env = this.environment(this.imports.env);
        }
        /** Mark the start of the instance. */
        start(inst) {
            if (this.libProvider !== undefined) {
                this.libProvider.start(inst);
            }
        }
        environment(initEnv) {
            // default env can be overriden by libraries.
            const defaultEnv = {
                "__cxa_thread_atexit": () => { },
                "emscripten_notify_memory_growth": (index) => { }
            };
            const wasmSafeCall = (self, args, num_args, result) => {
                const cfunc = this.packedCFuncTable[self];
                assert(cfunc !== undefined);
                return cfunc(self, args, num_args, result);
            };
            const wasmFunctionDeleter = (self) => {
                this.packedCFuncTable[self] = undefined;
                this.packedCFuncTableFreeId.push(self);
            };
            const newEnv = {
                "TVMFFIWasmSafeCall": wasmSafeCall,
                "TVMFFIWasmFunctionDeleter": wasmFunctionDeleter,
                "__console_log": (msg) => {
                    this.logger(msg);
                }
            };
            return Object.assign(defaultEnv, initEnv, newEnv);
        }
    }

    /** The start location of asynctify stack data */
    const ASYNCIFY_DATA_ADDR = 16;
    /** The data start of stack rewind/unwind */
    const ASYNCIFY_DATA_START = ASYNCIFY_DATA_ADDR + 8;
    /** The data end of stack rewind/unwind */
    const ASYNCIFY_DATA_END = 1024;
    /** Hold asynctify handler instance that runtime can use */
    class AsyncifyHandler {
        constructor(exports, memory) {
            /** current state kind */
            this.state = 0 /* AsyncifyStateKind.None */;
            /** The stored value before unwind */
            this.storedPromiseBeforeUnwind = null;
            // NOTE: asynctify do not work with exceptions
            // this implementation here is mainly for possible future compact
            /** The stored value that is resolved */
            this.storedValueBeforeRewind = null;
            /** The stored exception */
            this.storedExceptionBeforeRewind = null;
            this.exports = exports;
            this.initMemory(memory);
        }
        // NOTE: wrapImport and wrapExport are closely related to each other
        // We mark the logical jump pt in comments to increase the readability
        /**
         * Whether the wasm enables asynctify
         * @returns Whether the wasm enables asynctify
         */
        enabled() {
            return this.exports.asyncify_stop_rewind !== undefined;
        }
        /**
         * Get the current asynctify state
         *
         * @returns The current asynctify state
         */
        isNormalStackState() {
            return this.state == 0 /* AsyncifyStateKind.None */;
        }
        /**
         * Get the current asynctify state
         *
         * @returns The current asynctify state
         */
        getState() {
            return this.state;
        }
        /**
         * Wrap a function that can be used as import of the wasm asynctify layer
         *
         * @param func The input import function
         * @returns The wrapped function that can be registered to the system
         */
        wrapImport(func) {
            return (...args) => {
                // this is being called second time
                // where we are rewinding the stack
                if (this.getState() == 2 /* AsyncifyStateKind.Rewinding */) {
                    // JUMP-PT-REWIND: rewind will jump to this pt
                    // while rewinding the stack
                    this.stopRewind();
                    // the value has been resolved
                    if (this.storedValueBeforeRewind !== null) {
                        assert(this.storedExceptionBeforeRewind === null);
                        const result = this.storedValueBeforeRewind;
                        this.storedValueBeforeRewind = null;
                        return result;
                    }
                    else {
                        assert(this.storedValueBeforeRewind === null);
                        const error = this.storedExceptionBeforeRewind;
                        this.storedExceptionBeforeRewind = null;
                        throw error;
                    }
                }
                // this function is being called for the first time
                assert(this.getState() == 0 /* AsyncifyStateKind.None */);
                // call the function
                const value = func(...args);
                // if the value is promise
                // we need to unwind the stack
                // so the caller will be able to evaluate the promise
                if (isPromise(value)) {
                    // The next code step is JUMP-PT-UNWIND in wrapExport
                    // The value will be passed to that pt through storedPromiseBeforeUnwind
                    // getState() == Unwinding and we will enter the while loop in wrapExport
                    this.startUnwind();
                    assert(this.storedPromiseBeforeUnwind == null);
                    this.storedPromiseBeforeUnwind = value;
                    return undefined;
                }
                else {
                    // The next code step is JUMP-PT-UNWIND in wrapExport
                    // normal value, we don't have to do anything
                    // getState() == None and we will exit while loop there
                    return value;
                }
            };
        }
        /**
         * Warp an exported asynctify function so it can return promise
         *
         * @param func The input function
         * @returns The wrapped async function
         */
        wrapExport(func, onSuspend) {
            return (...args) => __awaiter(this, void 0, void 0, function* () {
                assert(this.getState() == 0 /* AsyncifyStateKind.None */);
                // call the original function
                let result = func(...args);
                // JUMP-PT-UNWIND
                // after calling the function
                // the caller may hit a unwinding point depending on
                // the if (isPromise(value)) condition in wrapImport
                while (this.getState() == 1 /* AsyncifyStateKind.Unwinding */) {
                    this.stopUnwind();
                    // The stack is unwound and no other JavaScript has run yet, so the
                    // caller can still take references before the await below.
                    if (onSuspend !== undefined) {
                        onSuspend();
                    }
                    // try to resolve the promise that the internal requested
                    // we then store it into the temp value in storedValueBeforeRewind
                    // which then get passed onto the function(see wrapImport)
                    // that can return the value
                    const storedPromiseBeforeUnwind = this.storedPromiseBeforeUnwind;
                    this.storedPromiseBeforeUnwind = null;
                    assert(this.storedExceptionBeforeRewind === null);
                    assert(this.storedValueBeforeRewind == null);
                    try {
                        this.storedValueBeforeRewind = yield storedPromiseBeforeUnwind;
                    }
                    catch (error) {
                        // the store exception
                        this.storedExceptionBeforeRewind = error;
                    }
                    assert(!isPromise(this.storedValueBeforeRewind));
                    // because we called asynctify_stop_unwind,the state is now none
                    assert(this.getState() == 0 /* AsyncifyStateKind.None */);
                    // re-enter the function, jump to JUMP-PT-REWIND in wrapImport
                    // the value will be passed to that point via storedValueBeforeRewind
                    //
                    // NOTE: we guarantee that if exception is throw the asynctify state
                    // will already be at None, this is because we will goto JUMP-PT-REWIND
                    // which will call aynctify_stop_rewind
                    this.startRewind();
                    result = func(...args);
                }
                return result;
            });
        }
        startRewind() {
            if (this.exports.asyncify_start_rewind === undefined) {
                throw Error("Asynctify is not enabled, please compile with -s ASYNCIFY=1 in emcc");
            }
            this.exports.asyncify_start_rewind(ASYNCIFY_DATA_ADDR);
            this.state = 2 /* AsyncifyStateKind.Rewinding */;
        }
        stopRewind() {
            if (this.exports.asyncify_stop_rewind === undefined) {
                throw Error("Asynctify is not enabled, please compile with -s ASYNCIFY=1 in emcc");
            }
            this.exports.asyncify_stop_rewind();
            this.state = 0 /* AsyncifyStateKind.None */;
        }
        startUnwind() {
            if (this.exports.asyncify_start_unwind === undefined) {
                throw Error("Asynctify is not enabled, please compile with -s ASYNCIFY=1 in emcc");
            }
            this.exports.asyncify_start_unwind(ASYNCIFY_DATA_ADDR);
            this.state = 1 /* AsyncifyStateKind.Unwinding */;
        }
        stopUnwind() {
            if (this.exports.asyncify_stop_unwind === undefined) {
                throw Error("Asynctify is not enabled, please compile with -s ASYNCIFY=1 in emcc");
            }
            this.exports.asyncify_stop_unwind();
            this.state = 0 /* AsyncifyStateKind.None */;
        }
        /**
         * Initialize the wasm memory to setup necessary meta-data
         * for asynctify handling
         * @param memory The memory ti
         */
        initMemory(memory) {
            // Set the meta-data at address ASYNCTIFY_DATA_ADDR
            new Int32Array(memory.buffer, ASYNCIFY_DATA_ADDR, 2).set([ASYNCIFY_DATA_START, ASYNCIFY_DATA_END]);
        }
    }

    function roundUpToFourBytes(nbytes) {
        if (!Number.isSafeInteger(nbytes) || nbytes < 0) {
            throw new Error(`Invalid WebGPU buffer size: ${nbytes}`);
        }
        const aligned = Math.ceil(nbytes / 4) * 4;
        if (!Number.isSafeInteger(aligned)) {
            throw new Error(`WebGPU buffer size is too large to align: ${nbytes}`);
        }
        return aligned;
    }
    function validateWebGPUCopyOffset(offset, name) {
        if (!Number.isSafeInteger(offset) || offset < 0 || offset % 4 != 0) {
            throw new Error(`${name} must be a nonnegative multiple of four: ${offset}`);
        }
    }
    /**
     * DetectGPU device in the environment.
     */
    function detectGPUDevice() {
        return __awaiter(this, arguments, void 0, function* (powerPreference = "high-performance") {
            if (typeof navigator !== "undefined" && navigator.gpu !== undefined) {
                const adapter = yield navigator.gpu.requestAdapter({ powerPreference });
                if (adapter == null) {
                    throw Error("Unable to find a compatible GPU. This issue might be because your computer doesn't have a GPU, or your system settings are not configured properly. " +
                        "Please check if your device has a GPU properly set up and if your your browser supports WebGPU. " +
                        "You can also consult your browser's compatibility chart to see if it supports WebGPU. " +
                        "For more information about WebGPU support in your browser, visit https://webgpureport.org/");
                }
                const computeMB = (value) => {
                    return Math.ceil(value / (1 << 20)) + "MB";
                };
                // more detailed error message
                let requiredMaxBufferSize = 1 << 30; // 1GB
                if (requiredMaxBufferSize > adapter.limits.maxBufferSize) {
                    // If 1GB is too large, try 256MB (default size stated in WebGPU doc)
                    const backupRequiredMaxBufferSize = 1 << 28; // 256MB
                    console.log(`Requested maxBufferSize exceeds limit. \n` +
                        `requested=${computeMB(requiredMaxBufferSize)}, \n` +
                        `limit=${computeMB(adapter.limits.maxBufferSize)}. \n` +
                        `WARNING: Falling back to ${computeMB(backupRequiredMaxBufferSize)}...`);
                    requiredMaxBufferSize = backupRequiredMaxBufferSize;
                    if (backupRequiredMaxBufferSize > adapter.limits.maxBufferSize) {
                        // Fail if 256MB is still too big
                        throw Error(`Cannot initialize runtime because of requested maxBufferSize ` +
                            `exceeds limit. requested=${computeMB(backupRequiredMaxBufferSize)}, ` +
                            `limit=${computeMB(adapter.limits.maxBufferSize)}. ` +
                            `Consider upgrading your browser.`);
                    }
                }
                let requiredMaxStorageBufferBindingSize = 1 << 30; // 1GB
                if (requiredMaxStorageBufferBindingSize > adapter.limits.maxStorageBufferBindingSize) {
                    // If 1GB is too large, try 128MB (default size stated in WebGPU doc)
                    const backupRequiredMaxStorageBufferBindingSize = 1 << 27; // 128MB
                    console.log(`Requested maxStorageBufferBindingSize exceeds limit. \n` +
                        `requested=${computeMB(requiredMaxStorageBufferBindingSize)}, \n` +
                        `limit=${computeMB(adapter.limits.maxStorageBufferBindingSize)}. \n` +
                        `WARNING: Falling back to ${computeMB(backupRequiredMaxStorageBufferBindingSize)}...`);
                    requiredMaxStorageBufferBindingSize = backupRequiredMaxStorageBufferBindingSize;
                    if (backupRequiredMaxStorageBufferBindingSize > adapter.limits.maxStorageBufferBindingSize) {
                        // Fail if 128MB is still too big
                        throw Error(`Cannot initialize runtime because of requested maxStorageBufferBindingSize ` +
                            `exceeds limit. requested=${computeMB(backupRequiredMaxStorageBufferBindingSize)}, ` +
                            `limit=${computeMB(adapter.limits.maxStorageBufferBindingSize)}. `);
                    }
                }
                const requiredMaxComputeWorkgroupStorageSize = 32 << 10;
                if (requiredMaxComputeWorkgroupStorageSize > adapter.limits.maxComputeWorkgroupStorageSize) {
                    throw Error(`Cannot initialize runtime because of requested maxComputeWorkgroupStorageSize ` +
                        `exceeds limit. requested=${requiredMaxComputeWorkgroupStorageSize}, ` +
                        `limit=${adapter.limits.maxComputeWorkgroupStorageSize}. `);
                }
                const requiredMaxStorageBuffersPerShaderStage = 10; // default is 8
                if (requiredMaxStorageBuffersPerShaderStage > adapter.limits.maxStorageBuffersPerShaderStage) {
                    throw Error(`Cannot initialize runtime because of requested maxStorageBuffersPerShaderStage ` +
                        `exceeds limit. requested=${requiredMaxStorageBuffersPerShaderStage}, ` +
                        `limit=${adapter.limits.maxStorageBuffersPerShaderStage}. `);
                }
                const candidates = [1024, 512, 256];
                const limit = adapter.limits.maxComputeInvocationsPerWorkgroup;
                const requiredMaxComputeInvocationsPerWorkgroup = candidates.find(x => x <= limit) || undefined;
                if (requiredMaxComputeInvocationsPerWorkgroup === undefined) {
                    console.log(`No candidate fits device limit=${limit}; will rely on defaults`);
                }
                else if (requiredMaxComputeInvocationsPerWorkgroup !== 1024) {
                    console.log(`Falling back to maxComputeInvocationsPerWorkgroup=${requiredMaxComputeInvocationsPerWorkgroup} ` +
                        `due to device limit=${limit}`);
                }
                const requiredFeatures = [];
                // Always require f16 if available
                if (adapter.features.has("shader-f16")) {
                    requiredFeatures.push("shader-f16");
                }
                if (adapter.features.has("subgroups")) {
                    requiredFeatures.push("subgroups");
                }
                // requestAdapterInfo() is deprecated, causing requestAdapterInfo to raise
                // issue when building. However, it is still needed for older browsers, hence `as any`.
                const adapterInfo = adapter.info || (yield adapter.requestAdapterInfo());
                const device = yield adapter.requestDevice({
                    requiredLimits: {
                        maxBufferSize: requiredMaxBufferSize,
                        maxStorageBufferBindingSize: requiredMaxStorageBufferBindingSize,
                        maxComputeWorkgroupStorageSize: requiredMaxComputeWorkgroupStorageSize,
                        maxStorageBuffersPerShaderStage: requiredMaxStorageBuffersPerShaderStage,
                        maxComputeInvocationsPerWorkgroup: requiredMaxComputeInvocationsPerWorkgroup,
                    },
                    requiredFeatures
                });
                return {
                    adapter: adapter,
                    adapterInfo: adapterInfo,
                    device: device
                };
            }
            else {
                return undefined;
            }
        });
    }
    /**
     * Create GPU buffer with `createBuffer()` but with error catching; destroy if error caught.
     * @param device The GPUDevice used to create a buffer.
     * @param descriptor The GPUBufferDescriptor passed to `createBuffer()`.
     * @returns The buffer created by `createBuffer()`.
     *
     * Note: We treat any error occurred at `createBuffer()` fatal and expect the user to handle
     *   `device.destroy()` with `device.lost.then()`.
     */
    function tryCreateBuffer(device, descriptor) {
        device.pushErrorScope("out-of-memory");
        device.pushErrorScope("validation");
        device.pushErrorScope("internal");
        const buffer = device.createBuffer(descriptor);
        // Destroy at most once even if multiple error types fire.
        Promise.all([
            device.popErrorScope(),
            device.popErrorScope(),
            device.popErrorScope(),
        ]).then((errors) => {
            const captured = errors.filter((error) => error !== null);
            if (captured.length > 0) {
                device.destroy();
                captured.forEach((error) => console.error(error));
            }
        }).catch((err) => {
            console.error("Failed to pop error scopes:", err);
        });
        return buffer;
    }
    const canvasRenderWGSL = `
@group(0) @binding(0) var my_sampler : sampler;
@group(0) @binding(1) var my_texture : texture_2d<f32>;

struct VertexOutput {
  @builtin(position) position : vec4<f32>,
  @location(0) uv : vec2<f32>,
}

@vertex
fn vertex_main(@builtin(vertex_index) vidx : u32) -> VertexOutput {
  const pos = array(
    vec2( 1.0,  1.0),
    vec2( 1.0, -1.0),
    vec2(-1.0, -1.0),
    vec2( 1.0,  1.0),
    vec2(-1.0, -1.0),
    vec2(-1.0,  1.0),
  );

  const uv = array(
    vec2(1.0, 0.0),
    vec2(1.0, 1.0),
    vec2(0.0, 1.0),
    vec2(1.0, 0.0),
    vec2(0.0, 1.0),
    vec2(0.0, 0.0),
  );

  var output : VertexOutput;
  output.position = vec4(pos[vidx], 0.0, 1.0);
  output.uv = uv[vidx];
  return output;
}

@fragment
fn fragment_main(@location(0) uv : vec2<f32>) -> @location(0) vec4<f32> {
  return textureSample(my_texture, my_sampler, uv);
}

@fragment
fn fragment_clear(@location(0) uv : vec2<f32>) -> @location(0) vec4<f32> {
  return vec4(1.0, 1.0, 1.0, 1.0);
}
`;
    class CanvasRenderManager {
        constructor(device, canvas) {
            this.device = device;
            const ctx = canvas.getContext("webgpu");
            if (ctx == null) {
                throw Error("Cannot bind WebGPU context");
            }
            // avoid possible ts complain
            this.canvasContext = ctx;
            this.canvasTextureFormat = navigator.gpu.getPreferredCanvasFormat();
            this.canvasContext.configure({
                device: this.device,
                format: this.canvasTextureFormat,
                alphaMode: "opaque",
            });
            this.renderPipeline = device.createRenderPipeline({
                layout: "auto",
                vertex: {
                    module: device.createShaderModule({
                        code: canvasRenderWGSL,
                    }),
                    entryPoint: "vertex_main",
                },
                fragment: {
                    module: device.createShaderModule({
                        code: canvasRenderWGSL,
                    }),
                    entryPoint: "fragment_main",
                    targets: [{
                            format: this.canvasTextureFormat,
                        }],
                },
                primitive: {
                    topology: "triangle-list",
                },
            });
            this.clearPipeline = device.createRenderPipeline({
                layout: "auto",
                vertex: {
                    module: device.createShaderModule({
                        code: canvasRenderWGSL,
                    }),
                    entryPoint: "vertex_main",
                },
                fragment: {
                    module: device.createShaderModule({
                        code: canvasRenderWGSL,
                    }),
                    entryPoint: "fragment_clear",
                    targets: [{
                            format: this.canvasTextureFormat,
                        }],
                },
                primitive: {
                    topology: "triangle-list",
                },
            });
            this.renderSampler = device.createSampler({
                magFilter: "linear",
                minFilter: "linear",
            });
            // staging texture always be in RGBA
            this.stagingTexture = device.createTexture({
                size: [canvas.height, canvas.width, 1],
                format: "rgba8unorm",
                usage: GPUTextureUsage.TEXTURE_BINDING |
                    GPUTextureUsage.COPY_DST |
                    GPUTextureUsage.RENDER_ATTACHMENT,
            });
        }
        clear() {
            const commandEncoder = this.device.createCommandEncoder();
            const passEncoder = commandEncoder.beginRenderPass({
                colorAttachments: [
                    {
                        view: this.canvasContext.getCurrentTexture().createView(),
                        clearValue: { r: 0.0, g: 0.0, b: 0.0, a: 1.0 },
                        loadOp: "clear",
                        storeOp: "store",
                    },
                ],
            });
            passEncoder.setPipeline(this.clearPipeline);
            const renderBindingGroup = this.device.createBindGroup({
                layout: this.renderPipeline.getBindGroupLayout(0),
                entries: [
                    { binding: 0, resource: this.renderSampler },
                    { binding: 1, resource: this.stagingTexture.createView() },
                ],
            });
            passEncoder.setBindGroup(0, renderBindingGroup);
            passEncoder.draw(6, 1, 0, 0);
            passEncoder.end();
            this.device.queue.submit([commandEncoder.finish()]);
        }
        draw(buffer, height, width) {
            // resize the staging texture
            if (height != this.stagingTexture.height || width != this.stagingTexture.width) {
                this.stagingTexture.destroy();
                this.stagingTexture = this.device.createTexture({
                    size: [height, width, 1],
                    format: "rgba8unorm",
                    usage: GPUTextureUsage.TEXTURE_BINDING |
                        GPUTextureUsage.COPY_DST |
                        GPUTextureUsage.RENDER_ATTACHMENT,
                });
            }
            const commandEncoder = this.device.createCommandEncoder();
            commandEncoder.copyBufferToTexture({
                buffer: buffer,
                offset: 0,
                bytesPerRow: this.stagingTexture.width * 4
            }, {
                texture: this.stagingTexture
            }, {
                width: this.stagingTexture.width,
                height: this.stagingTexture.height
            });
            const passEncoder = commandEncoder.beginRenderPass({
                colorAttachments: [
                    {
                        view: this.canvasContext.getCurrentTexture().createView(),
                        clearValue: { r: 0.0, g: 0.0, b: 0.0, a: 1.0 },
                        loadOp: "clear",
                        storeOp: "store",
                    },
                ],
            });
            passEncoder.setPipeline(this.renderPipeline);
            const renderBindingGroup = this.device.createBindGroup({
                layout: this.renderPipeline.getBindGroupLayout(0),
                entries: [
                    { binding: 0, resource: this.renderSampler },
                    { binding: 1, resource: this.stagingTexture.createView() },
                ],
            });
            passEncoder.setBindGroup(0, renderBindingGroup);
            passEncoder.draw(6, 1, 0, 0);
            passEncoder.end();
            this.device.queue.submit([commandEncoder.finish()]);
        }
        dispose() {
            this.stagingTexture.destroy();
        }
    }
    /**
     * WebGPU context
     * Manages all the webgpu resources here.
     */
    class WebGPUContext {
        constructor(memory, device) {
            // internal data
            this.bufferTable = [undefined];
            this.bufferTableFreeId = [];
            this.canvasRenderManager = undefined;
            // Pool of MAP_READ staging buffers to avoid per-copy create/destroy overhead
            this.readStagingBufferPool = [];
            this.maxReadStagingBuffers = 4;
            // Pending GPU→CPU copies, including storing the mapped data in WASM memory.
            this.pendingGPUToCPUCopy = null;
            // Whether a pending GPU→CPU copy is still the last queue operation.
            this.pendingGPUToCPUCopyIsQueueTail = false;
            // Batched command encoding: accumulate compute passes and GPU copies in a
            // single encoder, and submit only on flush to reduce JS-native transition overhead.
            this.pendingEncoder = null;
            // Pool of uniform buffers reused across flushes. Each dispatch in a batch
            // gets its own buffer (indexed by pendingDispatchCount). The pool grows
            // as needed but buffers are never destroyed — just reused next batch.
            this.uniformBufferPool = [];
            this.uniformBufferPoolSizes = [];
            this.pendingDispatchCount = 0;
            // flags for debugging
            // stats of the runtime.
            // peak allocation
            this.peakAllocatedBytes = 0;
            // current allocation
            this.currAllocatedBytes = 0;
            // all allocation(ignoring free)
            this.allAllocatedBytes = 0;
            // shader submit counter
            this.shaderSubmitCounter = 0;
            // limite number of shaders to be submitted, useful for debugging, default to -1
            this.debugShaderSubmitLimit = -1;
            // log and sync each step
            this.debugLogFinish = false;
            this.memory = memory;
            this.device = device;
        }
        /**
         * Flush all pending GPU commands by finishing and submitting the
         * accumulated command encoder.
         *
         * Must be called before:
         * - GPU→CPU readback (deviceCopyFromGPU)
         * - CPU→GPU writes (deviceCopyToGPU, copyRawBytesToBuffer)
         * - Buffer deallocation (deviceFreeDataSpace)
         * - Canvas drawing (drawImageFromBuffer)
         * - Queue sync (sync)
         */
        flushCommands() {
            if (this.pendingEncoder) {
                this.device.queue.submit([this.pendingEncoder.finish()]);
                this.pendingEncoder = null;
                this.pendingDispatchCount = 0;
                this.pendingGPUToCPUCopyIsQueueTail = false;
            }
        }
        /**
         * Dispose context.
         */
        dispose() {
            var _a, _b, _c;
            this.flushCommands();
            (_a = this.canvasRenderManager) === null || _a === void 0 ? void 0 : _a.dispose();
            this.bufferTableFreeId = [];
            while (this.bufferTable.length != 0) {
                (_b = this.bufferTable.pop()) === null || _b === void 0 ? void 0 : _b.destroy();
            }
            for (const buf of this.uniformBufferPool) {
                buf.destroy();
            }
            this.uniformBufferPool.length = 0;
            this.uniformBufferPoolSizes.length = 0;
            while (this.readStagingBufferPool.length != 0) {
                (_c = this.readStagingBufferPool.pop()) === null || _c === void 0 ? void 0 : _c.buffer.destroy();
            }
            this.device.destroy();
        }
        /**
         * Wait for all pending GPU tasks to complete
         */
        sync() {
            return __awaiter(this, void 0, void 0, function* () {
                this.flushCommands();
                const pendingRead = this.pendingGPUToCPUCopy;
                const pendingReadIsQueueTail = this.pendingGPUToCPUCopyIsQueueTail;
                this.pendingGPUToCPUCopy = null;
                this.pendingGPUToCPUCopyIsQueueTail = false;
                if (pendingRead && pendingReadIsQueueTail) {
                    yield pendingRead;
                }
                else {
                    const queueDone = this.device.queue.onSubmittedWorkDone();
                    if (pendingRead) {
                        yield Promise.all([pendingRead, queueDone]);
                    }
                    else {
                        yield queueDone;
                    }
                }
            });
        }
        /**
         * Obtain the runtime information in readable format.
         */
        runtimeStatsText() {
            let info = "peak-memory=" + Math.ceil(this.peakAllocatedBytes / (1 << 20)) + " MB";
            info += ", all-memory=" + Math.ceil(this.allAllocatedBytes / (1 << 20)) + " MB";
            info += ", shader-submissions=" + this.shaderSubmitCounter;
            return info;
        }
        /**
         * Draw image from data in storage buffer.
         * @param ptr The GPU ptr
         * @param height The height of the image.
         * @param width The width of the image.
         */
        drawImageFromBuffer(ptr, height, width) {
            if (this.canvasRenderManager == undefined) {
                throw Error("Do not have a canvas context, call bindCanvas first");
            }
            this.flushCommands();
            this.canvasRenderManager.draw(this.gpuBufferFromPtr(ptr), height, width);
            this.pendingGPUToCPUCopyIsQueueTail = false;
        }
        /**
         * Copy raw bytes into buffer ptr.
         *
         * @param rawBytes The raw bytes
         * @param toPtr The target gpu buffer ptr
         * @param toOffset The beginning offset
         * @param nbytes Number of bytes
         */
        copyRawBytesToBuffer(rawBytes, toPtr, toOffset, nbytes) {
            // Flush batched compute passes before writing, to preserve execution order.
            this.flushCommands();
            this.device.queue.writeBuffer(this.gpuBufferFromPtr(toPtr), toOffset, rawBytes, 0, nbytes);
            this.pendingGPUToCPUCopyIsQueueTail = false;
        }
        /**
         * Clear canvas
         */
        clearCanvas() {
            if (this.canvasRenderManager) {
                this.canvasRenderManager.clear();
                this.pendingGPUToCPUCopyIsQueueTail = false;
            }
        }
        /**
         * Bind a canvas element to the runtime.
         * @param canvas The HTML canvas/
         */
        bindCanvas(canvas) {
            this.canvasRenderManager = new CanvasRenderManager(this.device, canvas);
        }
        /**
         * Create a PackedFunc that runs the given shader
         * via createComputePipeline
         *
          * @param finfo The function information already parsed as a record.
         * @param code The shader data(in WGSL)
         * @returns The shader
         */
        createShader(finfo, code) {
            return this.createShadeInternal(finfo, code, false);
        }
        /**
         * Create a PackedFunc that runs the given shader asynchronously
         * via createComputePipelineAsync
         *
          * @param finfo The function information already parsed as a record.
         * @param code The shader data(in WGSL)
         * @returns The shader
         */
        createShaderAsync(finfo, code) {
            return __awaiter(this, void 0, void 0, function* () {
                return yield this.createShadeInternal(finfo, code, true);
            });
        }
        /**
         * Get a uniform buffer from the per-dispatch pool.
         *
         * Each dispatch in a batched encoder needs its own uniform buffer because
         * queue.writeBuffer() executes immediately while compute passes are deferred.
         * Reusing a shared buffer would overwrite data before earlier dispatches
         * consume it.
         *
         * The pool grows as needed. Buffers are reused across flushes (indexed by
         * dispatch position within the current batch). If the pool has no slot for
         * this dispatch, we flush first — this submits all pending passes, resets
         * pendingDispatchCount to 0, and allows reuse from the start of the pool.
         *
         * State after flush: the pending encoder and all bind group / buffer
         * references from prior dispatches are submitted and consumed. The new
         * dispatch starts a fresh encoder, so no stale state carries over.
         *
         * @param nbytes Minimum buffer size in bytes.
         * @returns A GPUBuffer with UNIFORM | COPY_DST usage, at least nbytes large.
         */
        getUniformFromPool(nbytes) {
            const dispatchIdx = this.pendingDispatchCount++;
            if (dispatchIdx < this.uniformBufferPool.length &&
                this.uniformBufferPoolSizes[dispatchIdx] >= nbytes) {
                return this.uniformBufferPool[dispatchIdx];
            }
            // Destroy old undersized buffer if it exists.
            if (dispatchIdx < this.uniformBufferPool.length) {
                this.uniformBufferPool[dispatchIdx].destroy();
            }
            const buffer = this.device.createBuffer({
                size: nbytes,
                usage: GPUBufferUsage.UNIFORM | GPUBufferUsage.COPY_DST,
            });
            this.uniformBufferPool[dispatchIdx] = buffer;
            this.uniformBufferPoolSizes[dispatchIdx] = nbytes;
            return buffer;
        }
        /**
         * Internal impl of createShader for both async and sync mode.
         *
          * @param finfo The function information already parsed as a record.
         * @param code The shader data(in WGSL)
         * @param asyncMode Whether use async mode.
         * @returns The shader function or promise of shader func.
         */
        createShadeInternal(finfo, code, asyncMode) {
            const dispatchToDim = [];
            let paramWriteAccess = [];
            for (let i = 0; i < finfo.launch_param_tags.length; ++i) {
                const tag = finfo.launch_param_tags[i];
                if (tag.startsWith("blockIdx.")) {
                    const target = tag.charCodeAt(tag.length - 1) - ("x".charCodeAt(0));
                    assert(target >= 0 && target < 3);
                    dispatchToDim.push(target);
                }
                else if (tag.startsWith("threadIdx.")) {
                    const target = tag.charCodeAt(tag.length - 1) - ("x".charCodeAt(0));
                    assert(target >= 0 && target < 3);
                    dispatchToDim.push(target + 3);
                }
                else if (tag.startsWith("paramWriteAccess:")) {
                    paramWriteAccess = JSON.parse(tag.substring(17));
                }
                else {
                    throw new Error("Cannot handle thread_axis " + tag);
                }
            }
            const layoutEntries = [];
            const bufferArgIndices = [];
            const podArgIndices = [];
            for (let i = 0; i < finfo.arg_types.length; ++i) {
                const dtype = finfo.arg_types[i];
                if (dtype == "handle") {
                    layoutEntries.push({
                        binding: bufferArgIndices.length,
                        visibility: GPUShaderStage.COMPUTE,
                        buffer: {
                            type: paramWriteAccess[bufferArgIndices.length] ? "storage" : "read-only-storage"
                        }
                    });
                    bufferArgIndices.push(i);
                }
                else if (dtype.startsWith("int") || dtype.startsWith("uint") || dtype.startsWith("float")) {
                    podArgIndices.push(i);
                }
                else {
                    throw new Error("Cannot handle argument type " + dtype + " in WebGPU shader");
                }
            }
            assert(paramWriteAccess.length == bufferArgIndices.length);
            // POD arguments are pass in the end
            layoutEntries.push({
                binding: bufferArgIndices.length,
                visibility: GPUShaderStage.COMPUTE,
                buffer: {
                    type: "uniform"
                }
            });
            const bindGroupLayout = this.device.createBindGroupLayout({
                entries: layoutEntries
            });
            const pipelineLayout = this.device.createPipelineLayout({
                bindGroupLayouts: [bindGroupLayout]
            });
            // Function to create the pipeline.
            const createShaderFunc = (pipeline) => {
                const submitShader = (...args) => {
                    if (this.debugShaderSubmitLimit != -1 &&
                        this.shaderSubmitCounter >= this.debugShaderSubmitLimit) {
                        this.shaderSubmitCounter += 1;
                        return;
                    }
                    // Reuse a single command encoder across dispatches; only flush on sync/readback.
                    if (!this.pendingEncoder) {
                        this.pendingEncoder = this.device.createCommandEncoder();
                    }
                    const compute = this.pendingEncoder.beginComputePass();
                    compute.setPipeline(pipeline);
                    const bindGroupEntries = [];
                    const numBufferOrPodArgs = bufferArgIndices.length + podArgIndices.length;
                    assert(args.length == numBufferOrPodArgs + dispatchToDim.length);
                    const workDim = [1, 1, 1, 1, 1, 1];
                    for (let i = 0; i < dispatchToDim.length; ++i) {
                        workDim[dispatchToDim[i]] = args[numBufferOrPodArgs + i];
                    }
                    // get around 65535 restriction of blockIdx.x
                    if (workDim[2] != 1) {
                        throw Error("WebGPU: blockIdx.z is reserved for internal use");
                    }
                    const packDimX = workDim[0];
                    // spread thinsg out into blockIdx.z
                    if (workDim[0] >= (1 << 16)) {
                        let wl_x = workDim[0];
                        let wl_z = workDim[2];
                        while (wl_x >= (1 << 16)) {
                            if (wl_x % 2 == 0) {
                                wl_x = wl_x / 2;
                            }
                            else {
                                // pad up
                                wl_x = (wl_x + 1) / 2;
                            }
                            wl_z *= 2;
                        }
                        workDim[0] = wl_x;
                        workDim[2] = wl_z;
                        assert(wl_x * wl_z >= packDimX);
                    }
                    for (let i = 0; i < bufferArgIndices.length; ++i) {
                        bindGroupEntries.push({
                            binding: i,
                            resource: {
                                buffer: this.gpuBufferFromPtr(args[bufferArgIndices[i]])
                            }
                        });
                    }
                    const sizeOfI32 = 4;
                    const bufBytes = (podArgIndices.length + 1) * sizeOfI32;
                    const podArgBuffer = this.getUniformFromPool(bufBytes);
                    const i32View = new Int32Array(podArgIndices.length + 1);
                    const u32View = new Uint32Array(i32View.buffer);
                    const f32View = new Float32Array(i32View.buffer);
                    for (let i = 0; i < podArgIndices.length; ++i) {
                        const value = args[podArgIndices[i]];
                        const dtype = finfo.arg_types[podArgIndices[i]];
                        if (dtype.startsWith("int")) {
                            i32View[i] = value;
                        }
                        else if (dtype.startsWith("uint")) {
                            u32View[i] = value;
                        }
                        else if (dtype.startsWith("float")) {
                            f32View[i] = value;
                        }
                        else {
                            throw Error("Unknown pod dtype " + dtype);
                        }
                    }
                    // always pass in dim z launching grid size in
                    u32View[podArgIndices.length] = packDimX;
                    this.device.queue.writeBuffer(podArgBuffer, 0, i32View.buffer);
                    bindGroupEntries.push({
                        binding: bufferArgIndices.length,
                        resource: {
                            buffer: podArgBuffer,
                            size: i32View.buffer.byteLength
                        }
                    });
                    compute.setBindGroup(0, this.device.createBindGroup({
                        layout: bindGroupLayout,
                        entries: bindGroupEntries
                    }));
                    compute.dispatchWorkgroups(workDim[0], workDim[1], workDim[2]);
                    compute.end();
                    // In debug mode, flush immediately so we can observe each submission.
                    if (this.debugLogFinish) {
                        this.flushCommands();
                        const currCounter = this.shaderSubmitCounter;
                        this.device.queue.onSubmittedWorkDone().then(() => {
                            console.log("[" + currCounter + "][Debug] finish shader" + finfo.name);
                        });
                    }
                    this.shaderSubmitCounter += 1;
                };
                return submitShader;
            };
            const shaderModule = this.device.createShaderModule({
                code: code,
                compilationHints: [
                    {
                        entryPoint: "main",
                        layout: pipelineLayout
                    }
                ]
            });
            if (asyncMode) {
                return this.device.createComputePipelineAsync({
                    layout: pipelineLayout,
                    compute: {
                        module: shaderModule,
                        entryPoint: finfo.name
                    }
                }).then((pipeline) => {
                    return createShaderFunc(pipeline);
                });
            }
            else {
                const pipeline = this.device.createComputePipeline({
                    layout: pipelineLayout,
                    compute: {
                        module: shaderModule,
                        entryPoint: finfo.name
                    }
                });
                return createShaderFunc(pipeline);
            }
        }
        /**
         * Get the device API according to its name
          * @param name The name of the API.
         * @returns The corresponding device api.
         */
        getDeviceAPI(name) {
            if (name == "deviceAllocDataSpace") {
                return (nbytes) => {
                    return this.deviceAllocDataSpace(nbytes);
                };
            }
            else if (name == "deviceFreeDataSpace") {
                return (ptr) => {
                    return this.deviceFreeDataSpace(ptr);
                };
            }
            else if (name == "deviceCopyToGPU") {
                return (from, to, toOffset, nbytes) => {
                    this.deviceCopyToGPU(from, to, toOffset, nbytes);
                };
            }
            else if (name == "deviceCopyFromGPU") {
                return (from, fromOffset, to, nbytes) => {
                    this.deviceCopyFromGPU(from, fromOffset, to, nbytes);
                };
            }
            else if (name == "deviceCopyWithinGPU") {
                return (from, fromOffset, to, toOffset, nbytes) => {
                    this.deviceCopyWithinGPU(from, fromOffset, to, toOffset, nbytes);
                };
            }
            else {
                throw new Error("Unknown DeviceAPI function " + name);
            }
        }
        // DeviceAPI
        deviceAllocDataSpace(nbytes) {
            // WebGPU buffer copies and queue writes operate in four-byte units.
            const allocationBytes = Math.max(4, roundUpToFourBytes(nbytes));
            const buffer = tryCreateBuffer(this.device, {
                size: allocationBytes,
                usage: GPUBufferUsage.STORAGE | GPUBufferUsage.COPY_SRC | GPUBufferUsage.COPY_DST,
            });
            this.currAllocatedBytes += buffer.size;
            this.allAllocatedBytes += buffer.size;
            if (this.currAllocatedBytes > this.peakAllocatedBytes) {
                this.peakAllocatedBytes = this.currAllocatedBytes;
            }
            const ptr = this.attachToBufferTable(buffer);
            return ptr;
        }
        deviceFreeDataSpace(ptr) {
            const idx = ptr;
            const buffer = this.bufferTable[idx];
            this.bufferTable[idx] = undefined;
            assert(buffer !== undefined);
            this.bufferTableFreeId.push(idx);
            this.currAllocatedBytes -= buffer.size;
            // Flush any pending compute passes that may reference this buffer
            // before destroying it, otherwise queue.submit() will fail with
            // "buffer used in submit while destroyed".
            this.flushCommands();
            buffer.destroy();
        }
        deviceCopyToGPU(from, to, toOffset, nbytes) {
            validateWebGPUCopyOffset(toOffset, "WebGPU destination offset");
            // Flush batched compute passes before writing to a GPU buffer,
            // otherwise the write may be reordered before pending dispatches
            // that read from the same buffer.
            this.flushCommands();
            let rawBytes = this.memory.viewRawBytes(from, nbytes);
            if (rawBytes.length % 4 !== 0) {
                // writeBuffer requires length to be multiples of 4, so we pad here
                const toPad = 4 - rawBytes.length % 4;
                const padded = new Uint8Array(rawBytes.length + toPad);
                padded.set(rawBytes);
                rawBytes = padded;
                nbytes = nbytes + toPad;
            }
            this.device.queue.writeBuffer(this.gpuBufferFromPtr(to), toOffset, rawBytes, 0, nbytes);
            this.pendingGPUToCPUCopyIsQueueTail = false;
        }
        /**
         * Get a MAP_READ staging buffer from the pool, or create one if none fits.
         * Uses first-fit-by-size: returns the first pooled buffer >= nbytes.
         */
        getOrCreateReadStagingBuffer(nbytes) {
            for (let i = 0; i < this.readStagingBufferPool.length; i++) {
                if (this.readStagingBufferPool[i].size >= nbytes) {
                    const entry = this.readStagingBufferPool.splice(i, 1)[0];
                    return entry.buffer;
                }
            }
            return tryCreateBuffer(this.device, {
                size: nbytes,
                usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST,
            });
        }
        /**
         * Return a MAP_READ staging buffer to the pool for reuse.
         * Evicts the smallest buffer if the pool is full.
         */
        recycleReadStagingBuffer(buf) {
            buf.unmap();
            if (this.readStagingBufferPool.length >= this.maxReadStagingBuffers) {
                // Evict smallest buffer to make room
                let minIdx = 0;
                for (let i = 1; i < this.readStagingBufferPool.length; i++) {
                    if (this.readStagingBufferPool[i].size < this.readStagingBufferPool[minIdx].size) {
                        minIdx = i;
                    }
                }
                this.readStagingBufferPool.splice(minIdx, 1)[0].buffer.destroy();
            }
            this.readStagingBufferPool.push({ buffer: buf, size: buf.size });
        }
        deviceCopyFromGPU(from, fromOffset, to, nbytes) {
            validateWebGPUCopyOffset(fromOffset, "WebGPU source offset");
            // Flush batched compute passes before the readback copy.
            this.flushCommands();
            if (nbytes == 0) {
                this.memory.storeRawBytes(to, new Uint8Array(0));
                return;
            }
            const copyBytes = roundUpToFourBytes(nbytes);
            const gpuTemp = this.getOrCreateReadStagingBuffer(copyBytes);
            const copyEncoder = this.device.createCommandEncoder();
            copyEncoder.copyBufferToBuffer(this.gpuBufferFromPtr(from), fromOffset, gpuTemp, 0, copyBytes);
            const copyCommands = copyEncoder.finish();
            this.device.queue.submit([copyCommands]);
            const readPromise = gpuTemp.mapAsync(GPUMapMode.READ).then(() => {
                const data = gpuTemp.getMappedRange(0, copyBytes);
                this.memory.storeRawBytes(to, new Uint8Array(data).subarray(0, nbytes));
                this.recycleReadStagingBuffer(gpuTemp);
            });
            // Chain with any existing pending read so sync() awaits all of them.
            this.pendingGPUToCPUCopy = this.pendingGPUToCPUCopy
                ? this.pendingGPUToCPUCopy.then(() => readPromise)
                : readPromise;
            this.pendingGPUToCPUCopyIsQueueTail = true;
        }
        deviceCopyWithinGPU(from, fromOffset, to, toOffset, nbytes) {
            // Keep copies in the same command encoder as compute dispatches. Command
            // ordering within the encoder preserves dependencies, while a later
            // readback, CPU write, deallocation, or sync provides the flush point.
            if (!this.pendingEncoder) {
                this.pendingEncoder = this.device.createCommandEncoder();
            }
            this.pendingEncoder.copyBufferToBuffer(this.gpuBufferFromPtr(from), fromOffset, this.gpuBufferFromPtr(to), toOffset, nbytes);
        }
        gpuBufferFromPtr(ptr) {
            const buffer = this.bufferTable[ptr];
            assert(buffer !== undefined);
            return buffer;
        }
        attachToBufferTable(buffer) {
            if (this.bufferTableFreeId.length != 0) {
                const idx = this.bufferTableFreeId.pop();
                this.bufferTable[idx] = buffer;
                return idx;
            }
            else {
                const idx = this.bufferTable.length;
                this.bufferTable.push(buffer);
                return idx;
            }
        }
    }

    /*
     * Licensed to the Apache Software Foundation (ASF) under one
     * or more contributor license agreements.  See the NOTICE file
     * distributed with this work for additional information
     * regarding copyright ownership.  The ASF licenses this file
     * to you under the Apache License, Version 2.0 (the
     * "License"); you may not use this file except in compliance
     * with the License.  You may obtain a copy of the License at
     *
     *   http://www.apache.org/licenses/LICENSE-2.0
     *
     * Unless required by applicable law or agreed to in writing,
     * software distributed under the License is distributed on an
     * "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY
     * KIND, either express or implied.  See the License for the
     * specific language governing permissions and limitations
     * under the License.
     */
    /**
     * A generic LRU (Least Recently Used) cache with bounded size.
     *
     * Entries are evicted in insertion order when the cache exceeds `maxSize`.
     * Uses a Map to maintain insertion order for O(1) LRU eviction.
     *
     * @typeParam K - Cache key type.
     * @typeParam V - Cache value type.
     */
    class LRUCache {
        constructor(maxSize, onEvict) {
            this.cache = new Map();
            this.maxSize = maxSize;
            this.onEvict = onEvict;
        }
        /**
         * Get a value from the cache, constructing it via `constructor` on miss.
         *
         * On hit: moves the entry to most-recently-used position and returns it.
         * On miss: calls `constructor()` to create the value, inserts it, and
         * returns it. If the cache is full, the least-recently-used entry is
         * evicted first.
         *
         * @param key The cache key.
         * @param constructor Factory function called on cache miss to produce the value.
         * @returns The cached or newly constructed value.
         */
        get(key, constructor) {
            const existing = this.cache.get(key);
            if (existing !== undefined) {
                // Move to most-recently-used position
                this.cache.delete(key);
                this.cache.set(key, existing);
                return existing;
            }
            // Evict LRU entry if at capacity
            if (this.cache.size >= this.maxSize) {
                const oldest = this.cache.keys().next().value;
                if (oldest !== undefined) {
                    if (this.onEvict) {
                        this.onEvict(oldest, this.cache.get(oldest));
                    }
                    this.cache.delete(oldest);
                }
            }
            const value = constructor();
            this.cache.set(key, value);
            return value;
        }
        /**
         * Check whether eviction would be needed for a new entry.
         *
         * Useful when the caller needs to perform side effects before eviction
         * (e.g. flushing pending GPU commands before destroying an evicted buffer).
         *
         * @param key The key to check.
         * @returns true if inserting `key` would trigger eviction of another entry.
         */
        needEviction(key) {
            if (this.cache.has(key))
                return false;
            return this.cache.size >= this.maxSize;
        }
        /**
         * Clear all cached entries.
         *
         * Does not dispose values — the caller is responsible for cleanup
         * (e.g. destroying GPU buffers) before calling invalidate.
         */
        invalidate() {
            this.cache.clear();
        }
        /** Number of entries currently in the cache. */
        get size() {
            return this.cache.size;
        }
        /** Iterate over all cached values (for disposal). */
        values() {
            return this.cache.values();
        }
    }
    /**
     * CacheState manages domain-specific caches for the WebGPU runtime.
     *
     * Currently contains:
     * - **shapeCache**: Caches TVM ShapeTuple objects keyed by dimension string.
     *   - Why: `makeShapeTuple()` is called on every tensor operation, crossing
     *     the JS→WASM FFI boundary each time. During LLM decode, the same shapes
     *     repeat every token (e.g. [1,32,128]), so caching avoids thousands of
     *     redundant FFI round-trips.
     *   - Invalidation: Cache entries may be evicted, but returned shape tuples
     *     hold independent references and remain valid for their caller's scope.
     *
     * Future additions (follow-up PR):
     * - **uniformCache**: Caches GPU uniform buffers keyed by content hash.
     *   - Why: Many dispatches use identical scalar arguments (matrix dims, etc.).
     *     Reusing the buffer avoids `createBuffer` + `writeBuffer` overhead.
     *   - Invalidation: Must invalidate on any GPU buffer deallocation, since
     *     buffer pointers can be reused by the allocator, making cached entries
     *     that reference the old buffer stale.
     */
    class CacheState {
        constructor(shapeCacheSize = 256) {
            this.shapeCache = new LRUCache(shapeCacheSize, (_key, value) => value.dispose());
        }
        /**
         * Compute the cache key for a shape tuple.
         *
         * @param shape Array of dimension values.
         * @returns String key suitable for shapeCache lookup.
         */
        static computeShapeKey(shape) {
            return shape.toString();
        }
        /**
         * Dispose all cached objects and clear all caches.
         */
        dispose() {
            for (const obj of this.shapeCache.values()) {
                obj.dispose();
            }
            this.shapeCache.invalidate();
        }
    }

    /*
     * Licensed to the Apache Software Foundation (ASF) under one
     * or more contributor license agreements.  See the NOTICE file
     * distributed with this work for additional information
     * regarding copyright ownership.  The ASF licenses this file
     * to you under the Apache License, Version 2.0 (the
     * "License"); you may not use this file except in compliance
     * with the License.  You may obtain a copy of the License at
     *
     *   http://www.apache.org/licenses/LICENSE-2.0
     *
     * Unless required by applicable law or agreed to in writing,
     * software distributed under the License is distributed on an
     * "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY
     * KIND, either express or implied.  See the License for the
     * specific language governing permissions and limitations
     * under the License.
     */
    const HASH_ALGORITHM$1 = "SHA-256";
    const OPFS_STORE_ROOT_DIRECTORY = "tvmjs-opfs-store";
    class OPFSStore {
        constructor(scope, accessMode = "async") {
            this.scope = scope;
            this.requestedAccessMode = accessMode;
            this.accessMode = OPFSStore.resolveAccessMode(accessMode);
        }
        static isAvailable() {
            const storage = OPFSStore.getStorageManager();
            return storage !== undefined && typeof storage.getDirectory === "function";
        }
        static resolveAccessMode(accessMode) {
            if (accessMode !== "auto") {
                return accessMode;
            }
            return OPFSStore.isDedicatedWorkerWithSyncAccessHandle()
                ? "sync"
                : "async";
        }
        has(url) {
            return __awaiter(this, void 0, void 0, function* () {
                try {
                    const entry = yield this.getStoredEntry(url);
                    if (entry === undefined) {
                        return false;
                    }
                    return this.hasExpectedPayloadSize(entry);
                }
                catch (err) {
                    if (this.handleCacheMissStateError(err)) {
                        return false;
                    }
                    throw err;
                }
            });
        }
        read(url) {
            return __awaiter(this, void 0, void 0, function* () {
                try {
                    const entry = yield this.getStoredEntry(url);
                    if (entry === undefined) {
                        return undefined;
                    }
                    const blob = yield entry.payloadHandle.getFile();
                    if (blob.size !== entry.record.nbytes) {
                        return undefined;
                    }
                    return new Response(blob, this.getResponseInit(entry.record));
                }
                catch (err) {
                    if (this.handleCacheMissStateError(err)) {
                        return undefined;
                    }
                    throw err;
                }
            });
        }
        readArrayBuffer(url) {
            return __awaiter(this, void 0, void 0, function* () {
                try {
                    const entry = yield this.getStoredEntry(url);
                    if (entry === undefined) {
                        return undefined;
                    }
                    const payload = yield this.readPayload(entry.payloadHandle);
                    return payload.byteLength === entry.record.nbytes ? payload : undefined;
                }
                catch (err) {
                    if (this.handleCacheMissStateError(err)) {
                        return undefined;
                    }
                    throw err;
                }
            });
        }
        write(url, response) {
            return __awaiter(this, void 0, void 0, function* () {
                var _a;
                try {
                    const directory = yield this.getScopedDirectory();
                    const baseName = yield this.hashUrl(url);
                    yield this.removeEntryIfExists(directory, this.getRecordFilename(baseName));
                    const payloadHandle = yield directory.getFileHandle(this.getPayloadFilename(baseName), { create: true });
                    const nbytes = yield this.writePayload(payloadHandle, response);
                    const recordHandle = yield directory.getFileHandle(this.getRecordFilename(baseName), { create: true });
                    const record = {
                        url,
                        nbytes,
                        contentType: (_a = response.headers.get("content-type")) !== null && _a !== void 0 ? _a : undefined,
                    };
                    yield this.writeRecord(recordHandle, record);
                }
                catch (err) {
                    this.resetDirectoryOnInvalidStateError(err);
                    throw err;
                }
            });
        }
        remove(url) {
            return __awaiter(this, void 0, void 0, function* () {
                try {
                    const directory = yield this.getScopedDirectory();
                    const baseName = yield this.hashUrl(url);
                    yield this.removeEntryIfExists(directory, this.getPayloadFilename(baseName));
                    yield this.removeEntryIfExists(directory, this.getRecordFilename(baseName));
                }
                catch (err) {
                    this.resetDirectoryOnInvalidStateError(err);
                    throw err;
                }
            });
        }
        getStoredEntry(url) {
            return __awaiter(this, void 0, void 0, function* () {
                const directory = yield this.getScopedDirectory();
                const baseName = yield this.hashUrl(url);
                const recordHandle = yield this.getFileHandleIfExists(directory, this.getRecordFilename(baseName), false);
                if (recordHandle === undefined) {
                    return undefined;
                }
                const record = yield this.readRecord(recordHandle);
                if (record === undefined || record.url !== url) {
                    return undefined;
                }
                const payloadHandle = yield this.getFileHandleIfExists(directory, this.getPayloadFilename(baseName), false);
                return payloadHandle === undefined ? undefined : { payloadHandle, record };
            });
        }
        static getStorageManager() {
            if (typeof navigator === "undefined") {
                return undefined;
            }
            return navigator.storage;
        }
        static isDedicatedWorkerWithSyncAccessHandle() {
            var _a, _b;
            const scope = globalThis;
            return (typeof scope.DedicatedWorkerGlobalScope === "function" &&
                globalThis instanceof scope.DedicatedWorkerGlobalScope &&
                typeof ((_b = (_a = scope.FileSystemFileHandle) === null || _a === void 0 ? void 0 : _a.prototype) === null || _b === void 0 ? void 0 : _b.createSyncAccessHandle) ===
                    "function");
        }
        getScopedDirectory() {
            return __awaiter(this, void 0, void 0, function* () {
                if (this.directoryPromise !== undefined) {
                    return this.directoryPromise;
                }
                // Cache scoped directory handle to avoid repeated tree traversal
                this.directoryPromise = (() => __awaiter(this, void 0, void 0, function* () {
                    const storage = OPFSStore.getStorageManager();
                    if (storage === undefined || typeof storage.getDirectory !== "function") {
                        throw new Error("OPFSStore: OPFS API unavailable.");
                    }
                    let directory = yield storage.getDirectory();
                    directory = yield directory.getDirectoryHandle(OPFS_STORE_ROOT_DIRECTORY, {
                        create: true,
                    });
                    const scopeParts = this.scope.split("/").filter((part) => part.length > 0);
                    for (const part of scopeParts) {
                        directory = yield directory.getDirectoryHandle(encodeURIComponent(part), { create: true });
                    }
                    return directory;
                }))();
                return this.directoryPromise;
            });
        }
        readRecord(fileHandle) {
            return __awaiter(this, void 0, void 0, function* () {
                try {
                    const text = yield (yield fileHandle.getFile()).text();
                    const parsed = JSON.parse(text);
                    if (parsed === undefined ||
                        parsed === null ||
                        typeof parsed !== "object" ||
                        typeof parsed.url !== "string" ||
                        !Number.isSafeInteger(parsed.nbytes) ||
                        parsed.nbytes < 0) {
                        return undefined;
                    }
                    const record = {
                        url: parsed.url,
                        nbytes: parsed.nbytes,
                    };
                    if (typeof parsed.contentType === "string") {
                        record.contentType = parsed.contentType;
                    }
                    return record;
                }
                catch (err) {
                    if (OPFSStore.getErrorName(err) === "SyntaxError" ||
                        this.handleCacheMissStateError(err)) {
                        return undefined;
                    }
                    throw err;
                }
            });
        }
        getResponseInit(record) {
            return record.contentType !== undefined
                ? { headers: { "content-type": record.contentType } }
                : undefined;
        }
        writeRecord(handle, record) {
            return __awaiter(this, void 0, void 0, function* () {
                const writable = yield handle.createWritable();
                try {
                    yield writable.write(new TextEncoder().encode(JSON.stringify(record)));
                    yield writable.close();
                }
                catch (err) {
                    try {
                        yield writable.abort();
                    }
                    catch (_a) {
                        // Preserve the original write error.
                    }
                    throw err;
                }
            });
        }
        readPayload(handle) {
            return __awaiter(this, void 0, void 0, function* () {
                const syncHandle = yield this.openSyncAccessHandle(handle, "read-only");
                return syncHandle !== undefined
                    ? this.readPayloadWithSyncHandle(syncHandle)
                    : (yield handle.getFile()).arrayBuffer();
            });
        }
        hasExpectedPayloadSize(entry) {
            return __awaiter(this, void 0, void 0, function* () {
                if (this.accessMode === "sync") {
                    const syncHandle = yield this.openSyncAccessHandle(entry.payloadHandle, "read-only");
                    if (syncHandle !== undefined) {
                        try {
                            return syncHandle.getSize() === entry.record.nbytes;
                        }
                        finally {
                            syncHandle.close();
                        }
                    }
                }
                const blob = yield entry.payloadHandle.getFile();
                return blob.size === entry.record.nbytes;
            });
        }
        writePayload(handle, response) {
            return __awaiter(this, void 0, void 0, function* () {
                const syncHandle = yield this.openSyncAccessHandle(handle, "readwrite");
                if (syncHandle !== undefined) {
                    return this.writePayloadWithSyncHandle(syncHandle, response);
                }
                return this.writePayloadWithWritable(handle, response);
            });
        }
        writePayloadWithWritable(handle, response) {
            return __awaiter(this, void 0, void 0, function* () {
                const writable = yield handle.createWritable();
                try {
                    if (response.body !== null) {
                        let nbytes = 0;
                        const reader = response.body.getReader();
                        try {
                            while (true) {
                                const { done, value } = yield reader.read();
                                if (done) {
                                    break;
                                }
                                yield writable.write(value);
                                nbytes += value.byteLength;
                            }
                        }
                        finally {
                            reader.releaseLock();
                        }
                        yield writable.close();
                        return nbytes;
                    }
                    const payload = yield response.arrayBuffer();
                    yield writable.write(payload);
                    yield writable.close();
                    return payload.byteLength;
                }
                catch (err) {
                    try {
                        yield writable.abort();
                    }
                    catch (_a) {
                        // Preserve the original write error.
                    }
                    throw err;
                }
            });
        }
        readPayloadWithSyncHandle(syncHandle) {
            try {
                const size = syncHandle.getSize();
                const payload = new ArrayBuffer(size);
                syncHandle.read(new Uint8Array(payload), { at: 0 });
                return payload;
            }
            finally {
                syncHandle.close();
            }
        }
        writePayloadWithSyncHandle(syncHandle, response) {
            return __awaiter(this, void 0, void 0, function* () {
                try {
                    syncHandle.truncate(0);
                    let offset = 0;
                    if (response.body !== null) {
                        const reader = response.body.getReader();
                        try {
                            while (true) {
                                const { done, value } = yield reader.read();
                                if (done) {
                                    break;
                                }
                                if (syncHandle.write(value, { at: offset }) !== value.byteLength) {
                                    throw new Error("OPFSStore: incomplete cache write.");
                                }
                                offset += value.byteLength;
                            }
                        }
                        finally {
                            reader.releaseLock();
                        }
                    }
                    else {
                        const payload = yield response.arrayBuffer();
                        if (syncHandle.write(new Uint8Array(payload), { at: 0 }) !== payload.byteLength) {
                            throw new Error("OPFSStore: incomplete cache write.");
                        }
                        offset = payload.byteLength;
                    }
                    syncHandle.flush();
                    return offset;
                }
                finally {
                    syncHandle.close();
                }
            });
        }
        openSyncAccessHandle(handle, mode) {
            return __awaiter(this, void 0, void 0, function* () {
                if (this.accessMode === "async") {
                    return undefined;
                }
                if (typeof handle.createSyncAccessHandle !== "function") {
                    throw this.createSyncUnavailableError();
                }
                try {
                    return yield handle.createSyncAccessHandle({ mode });
                }
                catch (err) {
                    const isLockContention = OPFSStore.getErrorName(err) === "NoModificationAllowedError";
                    if (this.requestedAccessMode === "auto" && isLockContention) {
                        return undefined;
                    }
                    throw err;
                }
            });
        }
        getFileHandleIfExists(directory, filename, create) {
            return __awaiter(this, void 0, void 0, function* () {
                try {
                    return yield directory.getFileHandle(filename, { create });
                }
                catch (err) {
                    if (OPFSStore.isNotFoundError(err)) {
                        // NotFound maps to cache miss semantics
                        return undefined;
                    }
                    throw err;
                }
            });
        }
        removeEntryIfExists(directory, filename) {
            return __awaiter(this, void 0, void 0, function* () {
                try {
                    yield directory.removeEntry(filename);
                }
                catch (err) {
                    if (OPFSStore.isNotFoundError(err)) {
                        // Delete is intentionally idempotent for missing entries
                        return;
                    }
                    throw err;
                }
            });
        }
        hashUrl(url) {
            return __awaiter(this, void 0, void 0, function* () {
                const textEncoder = new TextEncoder();
                const input = textEncoder.encode(url);
                if (typeof crypto === "undefined" ||
                    crypto.subtle === undefined ||
                    typeof crypto.subtle.digest !== "function") {
                    throw new Error("OPFSStore: crypto.subtle.digest is unavailable.");
                }
                const digest = yield crypto.subtle.digest(HASH_ALGORITHM$1, input);
                return Array.from(new Uint8Array(digest))
                    .map((byte) => byte.toString(16).padStart(2, "0"))
                    .join("");
            });
        }
        static isNotFoundError(err) {
            return OPFSStore.getErrorName(err) === "NotFoundError";
        }
        static isCacheMissStateError(err) {
            const name = OPFSStore.getErrorName(err);
            return name === "NotFoundError" || name === "InvalidStateError";
        }
        handleCacheMissStateError(err) {
            if (!OPFSStore.isCacheMissStateError(err)) {
                return false;
            }
            this.resetDirectoryOnInvalidStateError(err);
            return true;
        }
        resetDirectoryOnInvalidStateError(err) {
            if (OPFSStore.getErrorName(err) === "InvalidStateError") {
                this.directoryPromise = undefined;
            }
        }
        static getErrorName(err) {
            if (err && typeof err === "object" && "name" in err) {
                const name = err.name;
                return typeof name === "string" ? name : undefined;
            }
            return undefined;
        }
        getPayloadFilename(baseName) {
            return `${baseName}.bin`;
        }
        getRecordFilename(baseName) {
            return `${baseName}.record.json`;
        }
        createSyncUnavailableError() {
            const err = new Error("OPFSStore: createSyncAccessHandle unavailable; sync OPFS access requires a supported dedicated worker context.");
            err.name = "NotSupportedError";
            return err;
        }
    }

    /*
     * Licensed to the Apache Software Foundation (ASF) under one
     * or more contributor license agreements.  See the NOTICE file
     * distributed with this work for additional information
     * regarding copyright ownership.  The ASF licenses this file
     * to you under the Apache License, Version 2.0 (the
     * "License"); you may not use this file except in compliance
     * with the License.  You may obtain a copy of the License at
     *
     *   http://www.apache.org/licenses/LICENSE-2.0
     *
     * Unless required by applicable law or agreed to in writing,
     * software distributed under the License is distributed on an
     * "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY
     * KIND, either express or implied.  See the License for the
     * specific language governing permissions and limitations
     * under the License.
     */
    /**
     * Return a borrowed view of one tensor record within a shard.
     *
     * The returned view aliases the shard and is only valid for as long as the
     * shard data remains alive. Tensor-cache decoding consumes it synchronously.
     */
    function getTensorCacheRecordBytes(shardData, record) {
        const shardBytes = shardData instanceof Uint8Array ? shardData : new Uint8Array(shardData);
        const { byteOffset, nbytes } = record;
        if (!Number.isSafeInteger(byteOffset) || byteOffset < 0) {
            throw new Error(`Invalid tensor-cache byteOffset: ${byteOffset}`);
        }
        if (!Number.isSafeInteger(nbytes) || nbytes < 0) {
            throw new Error(`Invalid tensor-cache nbytes: ${nbytes}`);
        }
        const endOffset = byteOffset + nbytes;
        if (!Number.isSafeInteger(endOffset) || endOffset > shardBytes.byteLength) {
            throw new Error(`Tensor-cache record range [${byteOffset}, ${endOffset}) exceeds ` +
                `shard size ${shardBytes.byteLength}`);
        }
        return shardBytes.subarray(byteOffset, endOffset);
    }
    const HASH_ALGORITHM = "SHA-256";
    const DEFAULT_FETCH_OPTIONS = { method: "GET" };
    const COS_HASH_META_CACHE = "tvmjs-cos-hash-meta";
    let crossOriginFallbackWarningLogged = false;
    const GLOBAL_HASH_CACHE = new Map();
    class CrossOriginStorage {
        constructor() {
            this.hashCache = GLOBAL_HASH_CACHE;
        }
        static isAvailable() {
            var _a;
            if (typeof navigator === "undefined") {
                return false;
            }
            // Check for `getFileHandle()` itself, so that an implementation exposing
            // `navigator.crossOriginStorage` without the method falls back to the
            // default cache.
            return typeof ((_a = navigator.crossOriginStorage) === null || _a === void 0 ? void 0 : _a.getFileHandle) === "function";
        }
        match(request) {
            return __awaiter(this, void 0, void 0, function* () {
                const url = this.normalizeRequest(request);
                const hash = yield this.resolveHashDescriptor(url);
                if (!hash) {
                    return undefined;
                }
                try {
                    const api = this.getApi();
                    if (!api) {
                        return undefined;
                    }
                    const handle = yield api.getFileHandle(hash);
                    if (!handle) {
                        return undefined;
                    }
                    const blob = yield handle.getFile();
                    return new Response(blob);
                }
                catch (_a) {
                    return undefined;
                }
            });
        }
        put(request, response) {
            return __awaiter(this, void 0, void 0, function* () {
                const url = this.normalizeRequest(request);
                const blob = yield response.blob();
                const hash = yield this.getBlobHash(blob);
                const api = this.getApi();
                if (!api) {
                    throw new Error("Cross-origin storage API unavailable.");
                }
                const handle = yield api.getFileHandle(hash, { create: true, origins: "*" /* All origins */ });
                if (!handle) {
                    throw new Error("Cross-origin storage API returned no handle.");
                }
                const writableStream = yield handle.createWritable();
                yield writableStream.write(blob);
                yield writableStream.close();
                this.hashCache.set(url, hash);
                yield this.persistHashEntry(url, hash);
            });
        }
        delete(_request) {
            return __awaiter(this, void 0, void 0, function* () {
                // Cross-origin storage extension currently has no delete API.
                return;
            });
        }
        getApi() {
            if (!CrossOriginStorage.isAvailable()) {
                return undefined;
            }
            return navigator.crossOriginStorage;
        }
        normalizeRequest(request) {
            if (typeof request === "string") {
                return request;
            }
            if (request instanceof URL) {
                return request.href;
            }
            if (request instanceof Request) {
                return request.url;
            }
            if (request && typeof request.url === "string") {
                return request.url;
            }
            throw new Error("CrossOriginStorage: Unsupported request type.");
        }
        persistHashEntry(url, hash) {
            return __awaiter(this, void 0, void 0, function* () {
                try {
                    if (typeof caches === "undefined") {
                        return;
                    }
                    const store = yield caches.open(COS_HASH_META_CACHE);
                    yield store.put(url, new Response(JSON.stringify(hash)));
                }
                catch (_a) {
                    // best-effort: ignore storage errors
                }
            });
        }
        loadPersistedHashEntry(url) {
            return __awaiter(this, void 0, void 0, function* () {
                try {
                    if (typeof caches === "undefined") {
                        return null;
                    }
                    const store = yield caches.open(COS_HASH_META_CACHE);
                    const response = yield store.match(url);
                    if (!response) {
                        return null;
                    }
                    return JSON.parse(yield response.text());
                }
                catch (_a) {
                    return null;
                }
            });
        }
        resolveHashDescriptor(url) {
            return __awaiter(this, void 0, void 0, function* () {
                const cached = this.hashCache.get(url);
                if (cached) {
                    return cached;
                }
                // Check persistent store before falling back to network-based hash extraction.
                // This covers non-LFS files (JSON configs, tokenizers) and non-HuggingFace URLs
                // (e.g. GitHub raw .wasm files) whose hashes were computed from blob content on a
                // previous visit and persisted to the Cache API.
                const persisted = yield this.loadPersistedHashEntry(url);
                if (persisted) {
                    this.hashCache.set(url, persisted);
                    return persisted;
                }
                const hashValue = yield this.getFileHash(url);
                if (!hashValue) {
                    return null;
                }
                const descriptor = {
                    algorithm: HASH_ALGORITHM,
                    value: hashValue,
                };
                this.hashCache.set(url, descriptor);
                // Persist pointer-derived hashes so subsequent visits skip the LFS pointer
                // network request (especially important for models with many shards).
                yield this.persistHashEntry(url, descriptor);
                return descriptor;
            });
        }
        getFileHash(url) {
            return __awaiter(this, void 0, void 0, function* () {
                if (/\/resolve\//.test(url)) {
                    const pointerHash = yield this.extractHashFromPointer(url);
                    if (pointerHash) {
                        return pointerHash;
                    }
                }
                return null;
            });
        }
        extractHashFromPointer(url) {
            return __awaiter(this, void 0, void 0, function* () {
                const rawUrl = url.replace(/\/resolve\//, "/raw/");
                try {
                    const text = yield fetch(rawUrl).then((res) => res.text());
                    if (!text.includes("oid sha256:")) {
                        return null;
                    }
                    const match = text.match(/oid sha256:([A-Fa-f0-9]+)/);
                    return match ? match[1] : null;
                }
                catch (_a) {
                    return null;
                }
            });
        }
        getBlobHash(blob) {
            return __awaiter(this, void 0, void 0, function* () {
                const arrayBuffer = yield blob.arrayBuffer();
                const hashBuffer = yield crypto.subtle.digest(HASH_ALGORITHM, arrayBuffer);
                const hashArray = Array.from(new Uint8Array(hashBuffer));
                const hashHex = hashArray
                    .map((byte) => byte.toString(16).padStart(2, "0"))
                    .join("");
                return {
                    algorithm: HASH_ALGORITHM,
                    value: hashHex,
                };
            });
        }
    }
    /**
     * Cache to store model related data, implemented with the Cache API.
     */
    class ArtifactCache {
        constructor(scope) {
            this.scope = scope;
        }
        /**
         * Convert the Response object to the expected storetype instead
         */
        responseTostoretype(response, storetype) {
            return __awaiter(this, void 0, void 0, function* () {
                if (storetype === undefined) {
                    return response;
                }
                else if (storetype.toLowerCase() === "json") {
                    return yield response.json();
                }
                else if (storetype.toLowerCase() === "arraybuffer") {
                    return yield response.arrayBuffer();
                }
                else {
                    console.error("Unknown storage type " + storetype + ", returning raw response");
                    return response;
                }
            });
        }
        /**
         * fetch the corresponding url object in response or stored object format
         * @param url url
         * @param storetype the storage type for indexedDB
         * @param signal an optional abort signal to abort fetching
         * @returns response in json, arraybuffer or pure response format
         */
        fetchWithCache(url, storetype, signal) {
            return __awaiter(this, void 0, void 0, function* () {
                yield this.addToCache(url, storetype, signal);
                const result = yield this.cache.match(new Request(url));
                if (result === undefined) {
                    // Already called `addToCache()`, should expect the request in cache.
                    throw Error("Cannot fetch " + url);
                }
                return yield this.responseTostoretype(result, storetype);
            });
        }
        addToCache(url, storetype, signal) {
            return __awaiter(this, void 0, void 0, function* () {
                const request = new Request(url, signal ? { signal } : undefined);
                if (this.cache === undefined) {
                    this.cache = yield caches.open(this.scope);
                }
                const result = yield this.cache.match(request);
                if (result === undefined) {
                    yield this.cache.add(request);
                }
            });
        }
        /**
         * Determine if all keys exist in the cache
         * @param keys the url key list of the strings
         * @returns boolean value indicate if all keys are in cache
         */
        hasAllKeys(keys) {
            return __awaiter(this, void 0, void 0, function* () {
                if (this.cache === undefined) {
                    this.cache = yield caches.open(this.scope);
                }
                return this.cache.keys()
                    .then(requests => requests.map(request => request.url))
                    .then(cacheKeys => keys.every(key => cacheKeys.indexOf(key) !== -1))
                    .catch(() => false);
            });
        }
        /**
         * Delete the corresponding url object in cache
         * @param url the corresponding url object to be deleted
         */
        deleteInCache(url) {
            return __awaiter(this, void 0, void 0, function* () {
                if (this.cache === undefined) {
                    this.cache = yield caches.open(this.scope);
                }
                yield this.cache.delete(url);
            });
        }
    }
    /**
     * Cache by IndexedDB to support caching model data
     */
    class ArtifactIndexedDBCache {
        constructor(dbName) {
            this.dbVersion = 1;
            this.dbName = dbName;
        }
        /**
         * Init the indexed DB database if it is not initialized.
         */
        initDB() {
            return __awaiter(this, void 0, void 0, function* () {
                if (this.db != null) {
                    return; // the db is already inialized
                }
                return new Promise((resolve, reject) => {
                    const request = indexedDB.open(this.dbName, this.dbVersion);
                    request.onupgradeneeded = (event) => {
                        this.db = event.target.result;
                        if (!this.db.objectStoreNames.contains('urls')) {
                            this.db.createObjectStore('urls', { keyPath: 'url' });
                        }
                    };
                    request.onsuccess = (event) => {
                        this.db = event.target.result;
                        resolve();
                    };
                    request.onerror = (event) => {
                        console.error("Database error: ", event.target.error);
                        reject(event.target.error);
                    };
                });
            });
        }
        /**
         * Check if current url object is in indexedDB or not
         * @param url the url link
         * @returns boolean indicate if url object in indexedDB
         */
        isUrlInDB(url) {
            return __awaiter(this, void 0, void 0, function* () {
                return new Promise((resolve, reject) => {
                    var _a;
                    const transaction = (_a = this.db) === null || _a === void 0 ? void 0 : _a.transaction(['urls'], 'readonly');
                    if (transaction === undefined) {
                        return false;
                    }
                    const store = transaction.objectStore('urls');
                    const request = store.get(url);
                    request.onsuccess = () => {
                        resolve(request.result !== undefined);
                    };
                    request.onerror = (event) => {
                        reject(event.target.error);
                    };
                });
            });
        }
        asyncGetHelper(url) {
            return __awaiter(this, void 0, void 0, function* () {
                return new Promise((resolve, reject) => {
                    var _a;
                    let result;
                    const transaction = (_a = this.db) === null || _a === void 0 ? void 0 : _a.transaction(['urls'], 'readonly');
                    if (transaction === undefined) {
                        return false;
                    }
                    transaction.oncomplete = () => resolve(result);
                    transaction.onerror = () => reject(transaction.error);
                    const objectStore = transaction.objectStore('urls');
                    const getRequest = objectStore.get(url);
                    getRequest.onsuccess = () => {
                        result = getRequest.result;
                    };
                });
            });
        }
        fetchWithCache(url, storetype, signal) {
            return __awaiter(this, void 0, void 0, function* () {
                yield this.addToCache(url, storetype, signal);
                let result = yield this.asyncGetHelper(url);
                if (result === null) {
                    // previously null data in cache or somehow failed to add to cache, delete and retry
                    yield this.deleteInCache(url);
                    yield this.addToCache(url, storetype);
                    result = yield this.asyncGetHelper(url);
                }
                if (result != null && typeof result === "object" && "data" in result) {
                    // `storetype` not used here because the data stored in indexedDB is already in that type
                    return result.data;
                }
                throw Error("ArtifactIndexedDBCache failed to fetch: " + url);
            });
        }
        addToIndexedDB(url, response, storetype) {
            return __awaiter(this, void 0, void 0, function* () {
                yield this.initDB();
                let data;
                // IndexedDB, unlike the Cache API, stores the actual data object, so we convert reponse here.
                if (storetype != undefined) {
                    if (storetype.toLowerCase() === "json") {
                        data = yield response.json();
                    }
                    else if (storetype.toLocaleLowerCase() === "arraybuffer") {
                        data = yield response.arrayBuffer();
                    }
                    else {
                        throw Error("Unsupported storetyp for IndexedDB: " + storetype);
                    }
                }
                return new Promise((resolve, reject) => {
                    var _a;
                    const transaction = (_a = this.db) === null || _a === void 0 ? void 0 : _a.transaction(['urls'], 'readwrite');
                    if (transaction === undefined) {
                        return;
                    }
                    const store = transaction.objectStore('urls');
                    const request = store.add({ data, url }); // Index DB follows a {value, key} format, instead of {key, value} format!
                    request.onsuccess = () => resolve();
                    request.onerror = (event) => reject(event.target.error);
                });
            });
        }
        addToCache(url, storetype, signal) {
            return __awaiter(this, void 0, void 0, function* () {
                yield this.initDB(); // await the initDB process
                // If already cached, nothing to do
                const isInDB = yield this.isUrlInDB(url);
                if (isInDB) {
                    return;
                }
                try {
                    const response = yield fetch(url, signal ? { signal } : undefined);
                    if (!response.ok) {
                        throw new Error('Network response was not ok');
                    }
                    const response_copy = response.clone();
                    yield this.addToIndexedDB(url, response_copy, storetype);
                }
                catch (error) {
                    throw Error("Failed to store " + url + " with error: " + error);
                }
            });
        }
        hasAllKeys(keys) {
            return __awaiter(this, void 0, void 0, function* () {
                yield this.initDB(); // Ensure the DB is initialized
                if (!this.db) {
                    throw new Error('Database is not initialized');
                }
                return new Promise((resolve, reject) => {
                    const transaction = this.db.transaction(['urls'], 'readonly');
                    const store = transaction.objectStore('urls');
                    const promises = keys.map(key => {
                        return new Promise((resolve) => {
                            const request = store.get(key);
                            request.onsuccess = () => {
                                if (request.result === undefined) {
                                    resolve(false); // Key not found, resolve with false
                                }
                                else {
                                    resolve(true); // Key found, resolve with true
                                }
                            };
                            request.onerror = () => {
                                resolve(false); // On error, resolve as if the key was not found
                            };
                        });
                    });
                    Promise.all(promises).then(results => {
                        const allExist = results.every(exists => exists);
                        resolve(allExist);
                    }).catch(error => {
                        reject(error); // Reject the main promise if any of the promises are rejected
                    });
                });
            });
        }
        deleteInCache(url) {
            return __awaiter(this, void 0, void 0, function* () {
                var _a;
                yield this.initDB(); // Make sure the DB is initialized
                const transaction = (_a = this.db) === null || _a === void 0 ? void 0 : _a.transaction(['urls'], 'readwrite');
                if (transaction === undefined) {
                    return;
                }
                const store = transaction.objectStore('urls');
                const request = store.delete(url);
                // Await completion of the delete request
                yield new Promise((resolve, reject) => {
                    request.onsuccess = () => resolve();
                    request.onerror = () => reject(request.error);
                });
                return;
            });
        }
    }
    /**
     * Cache by Origin Private File System (OPFS).
     */
    class ArtifactOPFSCache {
        constructor(scope, accessMode = "async") {
            this.store = new OPFSStore(scope, accessMode);
        }
        static isAvailable() {
            return OPFSStore.isAvailable();
        }
        fetchWithCache(url, storetype, signal) {
            return __awaiter(this, void 0, void 0, function* () {
                // Try the cache first to avoid a redundant OPFS lookup on a hit.
                const cached = yield this.readFromCache(url, storetype);
                if (cached !== undefined) {
                    return cached;
                }
                yield this.addToCache(url, storetype, signal);
                const fetched = yield this.readFromCache(url, storetype);
                if (fetched === undefined) {
                    throw new Error("ArtifactOPFSCache failed to fetch: " + url);
                }
                return fetched;
            });
        }
        readFromCache(url, storetype) {
            return __awaiter(this, void 0, void 0, function* () {
                if ((storetype === null || storetype === void 0 ? void 0 : storetype.toLowerCase()) === "arraybuffer") {
                    return this.store.readArrayBuffer(url);
                }
                const cachedResponse = yield this.store.read(url);
                if (cachedResponse === undefined) {
                    return undefined;
                }
                return this.responseToStoreType(cachedResponse, storetype);
            });
        }
        addToCache(url, _storetype, signal) {
            return __awaiter(this, void 0, void 0, function* () {
                if (yield this.store.has(url)) {
                    return;
                }
                const request = new Request(url, signal ? Object.assign(Object.assign({}, DEFAULT_FETCH_OPTIONS), { signal }) : DEFAULT_FETCH_OPTIONS);
                const response = yield fetch(request);
                if (!response.ok) {
                    throw new Error(`ArtifactOPFSCache: Unable to fetch ${url}, received status ${response.status}`);
                }
                yield this.store.write(url, response);
            });
        }
        hasAllKeys(keys) {
            return __awaiter(this, void 0, void 0, function* () {
                const results = yield Promise.all(keys.map((key) => __awaiter(this, void 0, void 0, function* () { return yield this.store.has(key); })));
                return results.every((result) => result);
            });
        }
        deleteInCache(url) {
            return __awaiter(this, void 0, void 0, function* () {
                yield this.store.remove(url);
            });
        }
        writeResponse(url, response) {
            return this.store.write(url, response);
        }
        responseToStoreType(response, storetype) {
            return __awaiter(this, void 0, void 0, function* () {
                if (storetype === undefined) {
                    return response;
                }
                const format = storetype.toLowerCase();
                if (format === "json") {
                    return response.json();
                }
                if (format === "arraybuffer") {
                    return response.arrayBuffer();
                }
                return response;
            });
        }
    }
    /**
     * Cache by cross-origin storage extension.
     */
    class ArtifactCrossOriginStorageCache {
        constructor(_scope, storage = new CrossOriginStorage()) {
            this.storage = storage;
        }
        fetchWithCache(url, storetype, signal) {
            return __awaiter(this, void 0, void 0, function* () {
                const cachedResponse = yield this.storage.match(url);
                if (cachedResponse !== undefined) {
                    return this.responseToStoreType(cachedResponse, storetype);
                }
                yield this.addToCache(url, storetype, signal);
                const hydrated = yield this.storage.match(url);
                if (hydrated === undefined) {
                    throw new Error(`ArtifactCrossOriginStorageCache: failed to hydrate ${url}`);
                }
                return this.responseToStoreType(hydrated, storetype);
            });
        }
        addToCache(url, _storetype, signal) {
            return __awaiter(this, void 0, void 0, function* () {
                const existing = yield this.storage.match(url);
                if (existing !== undefined) {
                    return;
                }
                const request = new Request(url, signal ? Object.assign(Object.assign({}, DEFAULT_FETCH_OPTIONS), { signal }) : DEFAULT_FETCH_OPTIONS);
                const response = yield fetch(request);
                if (!response.ok) {
                    throw new Error(`ArtifactCrossOriginStorageCache: Unable to fetch ${url}, received status ${response.status}`);
                }
                yield this.storage.put(url, response.clone());
            });
        }
        hasAllKeys(keys) {
            return __awaiter(this, void 0, void 0, function* () {
                const results = yield Promise.all(keys.map((key) => __awaiter(this, void 0, void 0, function* () {
                    const cached = yield this.storage.match(key);
                    return cached !== undefined;
                })));
                return results.every((result) => result);
            });
        }
        deleteInCache(url) {
            return __awaiter(this, void 0, void 0, function* () {
                yield this.storage.delete(url);
            });
        }
        responseToStoreType(response, storetype) {
            return __awaiter(this, void 0, void 0, function* () {
                if (storetype === undefined) {
                    return response;
                }
                const format = storetype.toLowerCase();
                if (format === "json") {
                    return response.json();
                }
                if (format === "arraybuffer") {
                    return response.arrayBuffer();
                }
                return response;
            });
        }
    }
    function normalizeCacheType(cacheType) {
        if (cacheType === undefined) {
            return "cache";
        }
        const normalized = cacheType.toLowerCase();
        if (normalized === "cache") {
            return "cache";
        }
        if (normalized === "indexeddb") {
            return "indexeddb";
        }
        if (normalized === "cross-origin") {
            return "cross-origin";
        }
        if (normalized === "opfs") {
            return "opfs";
        }
        console.error("Unsupported cacheType: " + cacheType + ", using default ArtifactCache.");
        return "cache";
    }
    function isTensorCacheAccessOptions(value) {
        return typeof value === "object" && value !== null;
    }
    function normalizeCacheAccessOptions(cacheScopeOrOptions, cacheType) {
        if (isTensorCacheAccessOptions(cacheScopeOrOptions)) {
            return cacheScopeOrOptions;
        }
        return {
            cacheScope: cacheScopeOrOptions,
            cacheType: normalizeCacheType(cacheType),
        };
    }
    function createArtifactCache(scope, options = {}) {
        if (options.artifactCache !== undefined) {
            return options.artifactCache;
        }
        const cacheType = normalizeCacheType(options.cacheType);
        if (cacheType === "indexeddb") {
            return new ArtifactIndexedDBCache(scope);
        }
        if (cacheType === "cross-origin") {
            if (CrossOriginStorage.isAvailable()) {
                return new ArtifactCrossOriginStorageCache(scope);
            }
            if (!crossOriginFallbackWarningLogged) {
                console.warn("Cross-origin storage backend is unavailable; falling back to ArtifactCache.");
                crossOriginFallbackWarningLogged = true;
            }
        }
        if (cacheType === "opfs") {
            return new ArtifactOPFSCache(scope, options.opfsAccessMode);
        }
        return new ArtifactCache(scope);
    }
    function hasTensorInCache(tensorCacheUrl_1) {
        return __awaiter(this, arguments, void 0, function* (tensorCacheUrl, cacheScopeOrOptions = "tvmjs", cacheType = "cache") {
            var _a;
            const options = normalizeCacheAccessOptions(cacheScopeOrOptions, cacheType);
            const cacheScope = (_a = options.cacheScope) !== null && _a !== void 0 ? _a : "tvmjs";
            const artifactCache = createArtifactCache(cacheScope, options);
            const jsonUrl = new URL("tensor-cache.json", tensorCacheUrl).href;
            const hasJsonUrlInCache = yield artifactCache.hasAllKeys([jsonUrl]);
            if (!hasJsonUrlInCache) {
                return false;
            }
            const list = (yield artifactCache.fetchWithCache(jsonUrl, "json"))["records"];
            return yield artifactCache.hasAllKeys(list.map(key => new URL(key.dataPath, tensorCacheUrl).href));
        });
    }
    function deleteTensorCache(cacheUrl_1) {
        return __awaiter(this, arguments, void 0, function* (cacheUrl, cacheScopeOrOptions = "tvmjs", cacheType = "cache") {
            var _a;
            const options = normalizeCacheAccessOptions(cacheScopeOrOptions, cacheType);
            const cacheScope = (_a = options.cacheScope) !== null && _a !== void 0 ? _a : "tvmjs";
            const artifactCache = createArtifactCache(cacheScope, options);
            if (artifactCache instanceof ArtifactCrossOriginStorageCache) {
                // Cross-origin storage extension does not currently support programmatic deletion.
                return;
            }
            const jsonUrl = new URL("tensor-cache.json", cacheUrl).href;
            const list = yield artifactCache.fetchWithCache(jsonUrl, "json");
            const arrayentry = list["records"];
            const processShard = (i) => __awaiter(this, void 0, void 0, function* () {
                const dataUrl = new URL(arrayentry[i].dataPath, cacheUrl).href;
                yield artifactCache.deleteInCache(dataUrl);
            });
            yield Promise.all(arrayentry.map((_, index) => processShard(index)));
        });
    }

    function EmccWASI() {
    var Module=typeof Module!="undefined"?Module:{};var __wasmLib={};function __wasmLibInstantiateWasm(imports,successCallback){__wasmLib.imports=imports;__wasmLib.successCallback=successCallback;}function __wasmLibStart(wasmInstance){__wasmLib.successCallback(wasmInstance);}__wasmLib.start=__wasmLibStart;var Module={"instantiateWasm":__wasmLibInstantiateWasm,"wasmLibraryProvider":__wasmLib};var moduleOverrides=Object.assign({},Module);var arguments_=[];var thisProgram="./this.program";var quit_=(status,toThrow)=>{throw toThrow};var ENVIRONMENT_IS_WEB=typeof window=="object";var ENVIRONMENT_IS_WORKER=typeof importScripts=="function";var ENVIRONMENT_IS_NODE=typeof process=="object"&&typeof process.versions=="object"&&typeof process.versions.node=="string";var scriptDirectory="";function locateFile(path){if(Module["locateFile"]){return Module["locateFile"](path,scriptDirectory)}return scriptDirectory+path}var read_,readAsync,readBinary;if(ENVIRONMENT_IS_NODE){var fs=require("fs");var nodePath=require("path");if(ENVIRONMENT_IS_WORKER){scriptDirectory=nodePath.dirname(scriptDirectory)+"/";}else {scriptDirectory=__dirname+"/";}read_=(filename,binary)=>{filename=isFileURI(filename)?new URL(filename):nodePath.normalize(filename);return fs.readFileSync(filename,binary?undefined:"utf8")};readBinary=filename=>{var ret=read_(filename,true);if(!ret.buffer){ret=new Uint8Array(ret);}return ret};readAsync=(filename,onload,onerror,binary=true)=>{filename=isFileURI(filename)?new URL(filename):nodePath.normalize(filename);fs.readFile(filename,binary?undefined:"utf8",(err,data)=>{if(err)onerror(err);else onload(binary?data.buffer:data);});};if(!Module["thisProgram"]&&process.argv.length>1){thisProgram=process.argv[1].replace(/\\/g,"/");}arguments_=process.argv.slice(2);if(typeof module!="undefined"){module["exports"]=Module;}process.on("uncaughtException",ex=>{if(ex!=="unwind"&&!(ex instanceof ExitStatus)&&!(ex.context instanceof ExitStatus)){throw ex}});quit_=(status,toThrow)=>{process.exitCode=status;throw toThrow};}else if(ENVIRONMENT_IS_WEB||ENVIRONMENT_IS_WORKER){if(ENVIRONMENT_IS_WORKER){scriptDirectory=self.location.href;}else if(typeof document!="undefined"&&document.currentScript){scriptDirectory=document.currentScript.src;}if(scriptDirectory.startsWith("blob:")){scriptDirectory="";}else {scriptDirectory=scriptDirectory.substr(0,scriptDirectory.replace(/[?#].*/,"").lastIndexOf("/")+1);}{read_=url=>{var xhr=new XMLHttpRequest;xhr.open("GET",url,false);xhr.send(null);return xhr.responseText};if(ENVIRONMENT_IS_WORKER){readBinary=url=>{var xhr=new XMLHttpRequest;xhr.open("GET",url,false);xhr.responseType="arraybuffer";xhr.send(null);return new Uint8Array(xhr.response)};}readAsync=(url,onload,onerror)=>{var xhr=new XMLHttpRequest;xhr.open("GET",url,true);xhr.responseType="arraybuffer";xhr.onload=()=>{if(xhr.status==200||xhr.status==0&&xhr.response){onload(xhr.response);return}onerror();};xhr.onerror=onerror;xhr.send(null);};}}else;var out=Module["print"]||console.log.bind(console);var err=Module["printErr"]||console.error.bind(console);Object.assign(Module,moduleOverrides);moduleOverrides=null;if(Module["arguments"])arguments_=Module["arguments"];if(Module["thisProgram"])thisProgram=Module["thisProgram"];if(Module["quit"])quit_=Module["quit"];var wasmBinary;if(Module["wasmBinary"])wasmBinary=Module["wasmBinary"];var wasmMemory;var ABORT=false;var EXITSTATUS;var HEAP8,HEAPU8,HEAP32,HEAPU32,HEAP64;function updateMemoryViews(){var b=wasmMemory.buffer;Module["HEAP8"]=HEAP8=new Int8Array(b);Module["HEAP16"]=new Int16Array(b);Module["HEAPU8"]=HEAPU8=new Uint8Array(b);Module["HEAPU16"]=new Uint16Array(b);Module["HEAP32"]=HEAP32=new Int32Array(b);Module["HEAPU32"]=HEAPU32=new Uint32Array(b);Module["HEAPF32"]=new Float32Array(b);Module["HEAPF64"]=new Float64Array(b);Module["HEAP64"]=HEAP64=new BigInt64Array(b);Module["HEAPU64"]=new BigUint64Array(b);}var __ATPRERUN__=[];var __ATINIT__=[];var __ATMAIN__=[];var __ATPOSTRUN__=[];function preRun(){if(Module["preRun"]){if(typeof Module["preRun"]=="function")Module["preRun"]=[Module["preRun"]];while(Module["preRun"].length){addOnPreRun(Module["preRun"].shift());}}callRuntimeCallbacks(__ATPRERUN__);}function initRuntime(){if(!Module["noFSInit"]&&!FS.init.initialized)FS.init();FS.ignorePermissions=false;callRuntimeCallbacks(__ATINIT__);}function preMain(){callRuntimeCallbacks(__ATMAIN__);}function postRun(){if(Module["postRun"]){if(typeof Module["postRun"]=="function")Module["postRun"]=[Module["postRun"]];while(Module["postRun"].length){addOnPostRun(Module["postRun"].shift());}}callRuntimeCallbacks(__ATPOSTRUN__);}function addOnPreRun(cb){__ATPRERUN__.unshift(cb);}function addOnPostRun(cb){__ATPOSTRUN__.unshift(cb);}var runDependencies=0;var dependenciesFulfilled=null;function getUniqueRunDependency(id){return id}function addRunDependency(id){runDependencies++;Module["monitorRunDependencies"]?.(runDependencies);}function removeRunDependency(id){runDependencies--;Module["monitorRunDependencies"]?.(runDependencies);if(runDependencies==0){if(dependenciesFulfilled){var callback=dependenciesFulfilled;dependenciesFulfilled=null;callback();}}}function abort(what){Module["onAbort"]?.(what);what="Aborted("+what+")";err(what);ABORT=true;EXITSTATUS=1;what+=". Build with -sASSERTIONS for more info.";var e=new WebAssembly.RuntimeError(what);throw e}var dataURIPrefix="data:application/octet-stream;base64,";var isDataURI=filename=>filename.startsWith(dataURIPrefix);var isFileURI=filename=>filename.startsWith("file://");var wasmBinaryFile;wasmBinaryFile="tvmjs_runtime.wasm";if(!isDataURI(wasmBinaryFile)){wasmBinaryFile=locateFile(wasmBinaryFile);}function getBinarySync(file){if(file==wasmBinaryFile&&wasmBinary){return new Uint8Array(wasmBinary)}if(readBinary){return readBinary(file)}throw "both async and sync fetching of the wasm failed"}function getBinaryPromise(binaryFile){if(!wasmBinary&&(ENVIRONMENT_IS_WEB||ENVIRONMENT_IS_WORKER)){if(typeof fetch=="function"&&!isFileURI(binaryFile)){return fetch(binaryFile,{credentials:"same-origin"}).then(response=>{if(!response["ok"]){throw `failed to load wasm binary file at '${binaryFile}'`}return response["arrayBuffer"]()}).catch(()=>getBinarySync(binaryFile))}else if(readAsync){return new Promise((resolve,reject)=>{readAsync(binaryFile,response=>resolve(new Uint8Array(response)),reject);})}}return Promise.resolve().then(()=>getBinarySync(binaryFile))}function instantiateArrayBuffer(binaryFile,imports,receiver){return getBinaryPromise(binaryFile).then(binary=>WebAssembly.instantiate(binary,imports)).then(receiver,reason=>{err(`failed to asynchronously prepare wasm: ${reason}`);abort(reason);})}function instantiateAsync(binary,binaryFile,imports,callback){if(!binary&&typeof WebAssembly.instantiateStreaming=="function"&&!isDataURI(binaryFile)&&!isFileURI(binaryFile)&&!ENVIRONMENT_IS_NODE&&typeof fetch=="function"){return fetch(binaryFile,{credentials:"same-origin"}).then(response=>{var result=WebAssembly.instantiateStreaming(response,imports);return result.then(callback,function(reason){err(`wasm streaming compile failed: ${reason}`);err("falling back to ArrayBuffer instantiation");return instantiateArrayBuffer(binaryFile,imports,callback)})})}return instantiateArrayBuffer(binaryFile,imports,callback)}function createWasm(){var info={"env":wasmImports,"wasi_snapshot_preview1":wasmImports};function receiveInstance(instance,module){wasmExports=instance.exports;wasmExports=Asyncify.instrumentWasmExports(wasmExports);wasmMemory=wasmExports["memory"];updateMemoryViews();removeRunDependency();return wasmExports}addRunDependency();function receiveInstantiationResult(result){receiveInstance(result["instance"]);}if(Module["instantiateWasm"]){try{return Module["instantiateWasm"](info,receiveInstance)}catch(e){err(`Module.instantiateWasm callback failed with error: ${e}`);return false}}instantiateAsync(wasmBinary,wasmBinaryFile,info,receiveInstantiationResult);return {}}function ExitStatus(status){this.name="ExitStatus";this.message=`Program terminated with exit(${status})`;this.status=status;}var callRuntimeCallbacks=callbacks=>{while(callbacks.length>0){callbacks.shift()(Module);}};Module["noExitRuntime"]||true;function _TVMFFIWasmFunctionDeleter(){abort("missing function: TVMFFIWasmFunctionDeleter");}_TVMFFIWasmFunctionDeleter.stub=true;function _TVMFFIWasmSafeCall(){abort("missing function: TVMFFIWasmSafeCall");}_TVMFFIWasmSafeCall.stub=true;var _emscripten_get_now;_emscripten_get_now=()=>performance.now();var checkWasiClock=clock_id=>clock_id==0||clock_id==1||clock_id==2||clock_id==3;var MAX_INT53=9007199254740992;var MIN_INT53=-9007199254740992;var bigintToI53Checked=num=>num<MIN_INT53||num>MAX_INT53?NaN:Number(num);function _clock_time_get(clk_id,ignored_precision,ptime){if(!checkWasiClock(clk_id)){return 28}var now;if(clk_id===0){now=Date.now();}else {now=_emscripten_get_now();}var nsec=Math.round(now*1e3*1e3);HEAP32[ptime>>2]=nsec>>>0;HEAP32[ptime+4>>2]=nsec/Math.pow(2,32)>>>0;return 0}var _emscripten_notify_memory_growth=memoryIndex=>{updateMemoryViews();};var ENV={};var getExecutableName=()=>thisProgram||"./this.program";var getEnvStrings=()=>{if(!getEnvStrings.strings){var lang=(typeof navigator=="object"&&navigator.languages&&navigator.languages[0]||"C").replace("-","_")+".UTF-8";var env={"USER":"web_user","LOGNAME":"web_user","PATH":"/","PWD":"/","HOME":"/home/web_user","LANG":lang,"_":getExecutableName()};for(var x in ENV){if(ENV[x]===undefined)delete env[x];else env[x]=ENV[x];}var strings=[];for(var x in env){strings.push(`${x}=${env[x]}`);}getEnvStrings.strings=strings;}return getEnvStrings.strings};var stringToAscii=(str,buffer)=>{for(var i=0;i<str.length;++i){HEAP8[buffer++]=str.charCodeAt(i);}HEAP8[buffer]=0;};var _environ_get=(__environ,environ_buf)=>{var bufSize=0;getEnvStrings().forEach((string,i)=>{var ptr=environ_buf+bufSize;HEAPU32[__environ+i*4>>2]=ptr;stringToAscii(string,ptr);bufSize+=string.length+1;});return 0};var _environ_sizes_get=(penviron_count,penviron_buf_size)=>{var strings=getEnvStrings();HEAPU32[penviron_count>>2]=strings.length;var bufSize=0;strings.forEach(string=>bufSize+=string.length+1);HEAPU32[penviron_buf_size>>2]=bufSize;return 0};var PATH={isAbs:path=>path.charAt(0)==="/",splitPath:filename=>{var splitPathRe=/^(\/?|)([\s\S]*?)((?:\.{1,2}|[^\/]+?|)(\.[^.\/]*|))(?:[\/]*)$/;return splitPathRe.exec(filename).slice(1)},normalizeArray:(parts,allowAboveRoot)=>{var up=0;for(var i=parts.length-1;i>=0;i--){var last=parts[i];if(last==="."){parts.splice(i,1);}else if(last===".."){parts.splice(i,1);up++;}else if(up){parts.splice(i,1);up--;}}if(allowAboveRoot){for(;up;up--){parts.unshift("..");}}return parts},normalize:path=>{var isAbsolute=PATH.isAbs(path),trailingSlash=path.substr(-1)==="/";path=PATH.normalizeArray(path.split("/").filter(p=>!!p),!isAbsolute).join("/");if(!path&&!isAbsolute){path=".";}if(path&&trailingSlash){path+="/";}return (isAbsolute?"/":"")+path},dirname:path=>{var result=PATH.splitPath(path),root=result[0],dir=result[1];if(!root&&!dir){return "."}if(dir){dir=dir.substr(0,dir.length-1);}return root+dir},basename:path=>{if(path==="/")return "/";path=PATH.normalize(path);path=path.replace(/\/$/,"");var lastSlash=path.lastIndexOf("/");if(lastSlash===-1)return path;return path.substr(lastSlash+1)},join:(...paths)=>PATH.normalize(paths.join("/")),join2:(l,r)=>PATH.normalize(l+"/"+r)};var initRandomFill=()=>{if(typeof crypto=="object"&&typeof crypto["getRandomValues"]=="function"){return view=>crypto.getRandomValues(view)}else if(ENVIRONMENT_IS_NODE){try{var crypto_module=require("crypto");var randomFillSync=crypto_module["randomFillSync"];if(randomFillSync){return view=>crypto_module["randomFillSync"](view)}var randomBytes=crypto_module["randomBytes"];return view=>(view.set(randomBytes(view.byteLength)),view)}catch(e){}}abort("initRandomDevice");};var randomFill=view=>(randomFill=initRandomFill())(view);var PATH_FS={resolve:(...args)=>{var resolvedPath="",resolvedAbsolute=false;for(var i=args.length-1;i>=-1&&!resolvedAbsolute;i--){var path=i>=0?args[i]:FS.cwd();if(typeof path!="string"){throw new TypeError("Arguments to path.resolve must be strings")}else if(!path){return ""}resolvedPath=path+"/"+resolvedPath;resolvedAbsolute=PATH.isAbs(path);}resolvedPath=PATH.normalizeArray(resolvedPath.split("/").filter(p=>!!p),!resolvedAbsolute).join("/");return (resolvedAbsolute?"/":"")+resolvedPath||"."},relative:(from,to)=>{from=PATH_FS.resolve(from).substr(1);to=PATH_FS.resolve(to).substr(1);function trim(arr){var start=0;for(;start<arr.length;start++){if(arr[start]!=="")break}var end=arr.length-1;for(;end>=0;end--){if(arr[end]!=="")break}if(start>end)return [];return arr.slice(start,end-start+1)}var fromParts=trim(from.split("/"));var toParts=trim(to.split("/"));var length=Math.min(fromParts.length,toParts.length);var samePartsLength=length;for(var i=0;i<length;i++){if(fromParts[i]!==toParts[i]){samePartsLength=i;break}}var outputParts=[];for(var i=samePartsLength;i<fromParts.length;i++){outputParts.push("..");}outputParts=outputParts.concat(toParts.slice(samePartsLength));return outputParts.join("/")}};var UTF8Decoder=typeof TextDecoder!="undefined"?new TextDecoder("utf8"):undefined;var UTF8ArrayToString=(heapOrArray,idx,maxBytesToRead)=>{var endIdx=idx+maxBytesToRead;var endPtr=idx;while(heapOrArray[endPtr]&&!(endPtr>=endIdx))++endPtr;if(endPtr-idx>16&&heapOrArray.buffer&&UTF8Decoder){return UTF8Decoder.decode(heapOrArray.subarray(idx,endPtr))}var str="";while(idx<endPtr){var u0=heapOrArray[idx++];if(!(u0&128)){str+=String.fromCharCode(u0);continue}var u1=heapOrArray[idx++]&63;if((u0&224)==192){str+=String.fromCharCode((u0&31)<<6|u1);continue}var u2=heapOrArray[idx++]&63;if((u0&240)==224){u0=(u0&15)<<12|u1<<6|u2;}else {u0=(u0&7)<<18|u1<<12|u2<<6|heapOrArray[idx++]&63;}if(u0<65536){str+=String.fromCharCode(u0);}else {var ch=u0-65536;str+=String.fromCharCode(55296|ch>>10,56320|ch&1023);}}return str};var FS_stdin_getChar_buffer=[];var lengthBytesUTF8=str=>{var len=0;for(var i=0;i<str.length;++i){var c=str.charCodeAt(i);if(c<=127){len++;}else if(c<=2047){len+=2;}else if(c>=55296&&c<=57343){len+=4;++i;}else {len+=3;}}return len};var stringToUTF8Array=(str,heap,outIdx,maxBytesToWrite)=>{if(!(maxBytesToWrite>0))return 0;var startIdx=outIdx;var endIdx=outIdx+maxBytesToWrite-1;for(var i=0;i<str.length;++i){var u=str.charCodeAt(i);if(u>=55296&&u<=57343){var u1=str.charCodeAt(++i);u=65536+((u&1023)<<10)|u1&1023;}if(u<=127){if(outIdx>=endIdx)break;heap[outIdx++]=u;}else if(u<=2047){if(outIdx+1>=endIdx)break;heap[outIdx++]=192|u>>6;heap[outIdx++]=128|u&63;}else if(u<=65535){if(outIdx+2>=endIdx)break;heap[outIdx++]=224|u>>12;heap[outIdx++]=128|u>>6&63;heap[outIdx++]=128|u&63;}else {if(outIdx+3>=endIdx)break;heap[outIdx++]=240|u>>18;heap[outIdx++]=128|u>>12&63;heap[outIdx++]=128|u>>6&63;heap[outIdx++]=128|u&63;}}heap[outIdx]=0;return outIdx-startIdx};function intArrayFromString(stringy,dontAddNull,length){var len=lengthBytesUTF8(stringy)+1;var u8array=new Array(len);var numBytesWritten=stringToUTF8Array(stringy,u8array,0,u8array.length);u8array.length=numBytesWritten;return u8array}var FS_stdin_getChar=()=>{if(!FS_stdin_getChar_buffer.length){var result=null;if(ENVIRONMENT_IS_NODE){var BUFSIZE=256;var buf=Buffer.alloc(BUFSIZE);var bytesRead=0;var fd=process.stdin.fd;try{bytesRead=fs.readSync(fd,buf);}catch(e){if(e.toString().includes("EOF"))bytesRead=0;else throw e}if(bytesRead>0){result=buf.slice(0,bytesRead).toString("utf-8");}else {result=null;}}else if(typeof window!="undefined"&&typeof window.prompt=="function"){result=window.prompt("Input: ");if(result!==null){result+="\n";}}else if(typeof readline=="function"){result=readline();if(result!==null){result+="\n";}}if(!result){return null}FS_stdin_getChar_buffer=intArrayFromString(result);}return FS_stdin_getChar_buffer.shift()};var TTY={ttys:[],init(){},shutdown(){},register(dev,ops){TTY.ttys[dev]={input:[],output:[],ops:ops};FS.registerDevice(dev,TTY.stream_ops);},stream_ops:{open(stream){var tty=TTY.ttys[stream.node.rdev];if(!tty){throw new FS.ErrnoError(43)}stream.tty=tty;stream.seekable=false;},close(stream){stream.tty.ops.fsync(stream.tty);},fsync(stream){stream.tty.ops.fsync(stream.tty);},read(stream,buffer,offset,length,pos){if(!stream.tty||!stream.tty.ops.get_char){throw new FS.ErrnoError(60)}var bytesRead=0;for(var i=0;i<length;i++){var result;try{result=stream.tty.ops.get_char(stream.tty);}catch(e){throw new FS.ErrnoError(29)}if(result===undefined&&bytesRead===0){throw new FS.ErrnoError(6)}if(result===null||result===undefined)break;bytesRead++;buffer[offset+i]=result;}if(bytesRead){stream.node.timestamp=Date.now();}return bytesRead},write(stream,buffer,offset,length,pos){if(!stream.tty||!stream.tty.ops.put_char){throw new FS.ErrnoError(60)}try{for(var i=0;i<length;i++){stream.tty.ops.put_char(stream.tty,buffer[offset+i]);}}catch(e){throw new FS.ErrnoError(29)}if(length){stream.node.timestamp=Date.now();}return i}},default_tty_ops:{get_char(tty){return FS_stdin_getChar()},put_char(tty,val){if(val===null||val===10){out(UTF8ArrayToString(tty.output,0));tty.output=[];}else {if(val!=0)tty.output.push(val);}},fsync(tty){if(tty.output&&tty.output.length>0){out(UTF8ArrayToString(tty.output,0));tty.output=[];}},ioctl_tcgets(tty){return {c_iflag:25856,c_oflag:5,c_cflag:191,c_lflag:35387,c_cc:[3,28,127,21,4,0,1,0,17,19,26,0,18,15,23,22,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0]}},ioctl_tcsets(tty,optional_actions,data){return 0},ioctl_tiocgwinsz(tty){return [24,80]}},default_tty1_ops:{put_char(tty,val){if(val===null||val===10){err(UTF8ArrayToString(tty.output,0));tty.output=[];}else {if(val!=0)tty.output.push(val);}},fsync(tty){if(tty.output&&tty.output.length>0){err(UTF8ArrayToString(tty.output,0));tty.output=[];}}}};var mmapAlloc=size=>{abort();};var MEMFS={ops_table:null,mount(mount){return MEMFS.createNode(null,"/",16384|511,0)},createNode(parent,name,mode,dev){if(FS.isBlkdev(mode)||FS.isFIFO(mode)){throw new FS.ErrnoError(63)}MEMFS.ops_table||={dir:{node:{getattr:MEMFS.node_ops.getattr,setattr:MEMFS.node_ops.setattr,lookup:MEMFS.node_ops.lookup,mknod:MEMFS.node_ops.mknod,rename:MEMFS.node_ops.rename,unlink:MEMFS.node_ops.unlink,rmdir:MEMFS.node_ops.rmdir,readdir:MEMFS.node_ops.readdir,symlink:MEMFS.node_ops.symlink},stream:{llseek:MEMFS.stream_ops.llseek}},file:{node:{getattr:MEMFS.node_ops.getattr,setattr:MEMFS.node_ops.setattr},stream:{llseek:MEMFS.stream_ops.llseek,read:MEMFS.stream_ops.read,write:MEMFS.stream_ops.write,allocate:MEMFS.stream_ops.allocate,mmap:MEMFS.stream_ops.mmap,msync:MEMFS.stream_ops.msync}},link:{node:{getattr:MEMFS.node_ops.getattr,setattr:MEMFS.node_ops.setattr,readlink:MEMFS.node_ops.readlink},stream:{}},chrdev:{node:{getattr:MEMFS.node_ops.getattr,setattr:MEMFS.node_ops.setattr},stream:FS.chrdev_stream_ops}};var node=FS.createNode(parent,name,mode,dev);if(FS.isDir(node.mode)){node.node_ops=MEMFS.ops_table.dir.node;node.stream_ops=MEMFS.ops_table.dir.stream;node.contents={};}else if(FS.isFile(node.mode)){node.node_ops=MEMFS.ops_table.file.node;node.stream_ops=MEMFS.ops_table.file.stream;node.usedBytes=0;node.contents=null;}else if(FS.isLink(node.mode)){node.node_ops=MEMFS.ops_table.link.node;node.stream_ops=MEMFS.ops_table.link.stream;}else if(FS.isChrdev(node.mode)){node.node_ops=MEMFS.ops_table.chrdev.node;node.stream_ops=MEMFS.ops_table.chrdev.stream;}node.timestamp=Date.now();if(parent){parent.contents[name]=node;parent.timestamp=node.timestamp;}return node},getFileDataAsTypedArray(node){if(!node.contents)return new Uint8Array(0);if(node.contents.subarray)return node.contents.subarray(0,node.usedBytes);return new Uint8Array(node.contents)},expandFileStorage(node,newCapacity){var prevCapacity=node.contents?node.contents.length:0;if(prevCapacity>=newCapacity)return;var CAPACITY_DOUBLING_MAX=1024*1024;newCapacity=Math.max(newCapacity,prevCapacity*(prevCapacity<CAPACITY_DOUBLING_MAX?2:1.125)>>>0);if(prevCapacity!=0)newCapacity=Math.max(newCapacity,256);var oldContents=node.contents;node.contents=new Uint8Array(newCapacity);if(node.usedBytes>0)node.contents.set(oldContents.subarray(0,node.usedBytes),0);},resizeFileStorage(node,newSize){if(node.usedBytes==newSize)return;if(newSize==0){node.contents=null;node.usedBytes=0;}else {var oldContents=node.contents;node.contents=new Uint8Array(newSize);if(oldContents){node.contents.set(oldContents.subarray(0,Math.min(newSize,node.usedBytes)));}node.usedBytes=newSize;}},node_ops:{getattr(node){var attr={};attr.dev=FS.isChrdev(node.mode)?node.id:1;attr.ino=node.id;attr.mode=node.mode;attr.nlink=1;attr.uid=0;attr.gid=0;attr.rdev=node.rdev;if(FS.isDir(node.mode)){attr.size=4096;}else if(FS.isFile(node.mode)){attr.size=node.usedBytes;}else if(FS.isLink(node.mode)){attr.size=node.link.length;}else {attr.size=0;}attr.atime=new Date(node.timestamp);attr.mtime=new Date(node.timestamp);attr.ctime=new Date(node.timestamp);attr.blksize=4096;attr.blocks=Math.ceil(attr.size/attr.blksize);return attr},setattr(node,attr){if(attr.mode!==undefined){node.mode=attr.mode;}if(attr.timestamp!==undefined){node.timestamp=attr.timestamp;}if(attr.size!==undefined){MEMFS.resizeFileStorage(node,attr.size);}},lookup(parent,name){throw FS.genericErrors[44]},mknod(parent,name,mode,dev){return MEMFS.createNode(parent,name,mode,dev)},rename(old_node,new_dir,new_name){if(FS.isDir(old_node.mode)){var new_node;try{new_node=FS.lookupNode(new_dir,new_name);}catch(e){}if(new_node){for(var i in new_node.contents){throw new FS.ErrnoError(55)}}}delete old_node.parent.contents[old_node.name];old_node.parent.timestamp=Date.now();old_node.name=new_name;new_dir.contents[new_name]=old_node;new_dir.timestamp=old_node.parent.timestamp;old_node.parent=new_dir;},unlink(parent,name){delete parent.contents[name];parent.timestamp=Date.now();},rmdir(parent,name){var node=FS.lookupNode(parent,name);for(var i in node.contents){throw new FS.ErrnoError(55)}delete parent.contents[name];parent.timestamp=Date.now();},readdir(node){var entries=[".",".."];for(var key of Object.keys(node.contents)){entries.push(key);}return entries},symlink(parent,newname,oldpath){var node=MEMFS.createNode(parent,newname,511|40960,0);node.link=oldpath;return node},readlink(node){if(!FS.isLink(node.mode)){throw new FS.ErrnoError(28)}return node.link}},stream_ops:{read(stream,buffer,offset,length,position){var contents=stream.node.contents;if(position>=stream.node.usedBytes)return 0;var size=Math.min(stream.node.usedBytes-position,length);if(size>8&&contents.subarray){buffer.set(contents.subarray(position,position+size),offset);}else {for(var i=0;i<size;i++)buffer[offset+i]=contents[position+i];}return size},write(stream,buffer,offset,length,position,canOwn){if(buffer.buffer===HEAP8.buffer){canOwn=false;}if(!length)return 0;var node=stream.node;node.timestamp=Date.now();if(buffer.subarray&&(!node.contents||node.contents.subarray)){if(canOwn){node.contents=buffer.subarray(offset,offset+length);node.usedBytes=length;return length}else if(node.usedBytes===0&&position===0){node.contents=buffer.slice(offset,offset+length);node.usedBytes=length;return length}else if(position+length<=node.usedBytes){node.contents.set(buffer.subarray(offset,offset+length),position);return length}}MEMFS.expandFileStorage(node,position+length);if(node.contents.subarray&&buffer.subarray){node.contents.set(buffer.subarray(offset,offset+length),position);}else {for(var i=0;i<length;i++){node.contents[position+i]=buffer[offset+i];}}node.usedBytes=Math.max(node.usedBytes,position+length);return length},llseek(stream,offset,whence){var position=offset;if(whence===1){position+=stream.position;}else if(whence===2){if(FS.isFile(stream.node.mode)){position+=stream.node.usedBytes;}}if(position<0){throw new FS.ErrnoError(28)}return position},allocate(stream,offset,length){MEMFS.expandFileStorage(stream.node,offset+length);stream.node.usedBytes=Math.max(stream.node.usedBytes,offset+length);},mmap(stream,length,position,prot,flags){if(!FS.isFile(stream.node.mode)){throw new FS.ErrnoError(43)}var ptr;var allocated;var contents=stream.node.contents;if(!(flags&2)&&contents.buffer===HEAP8.buffer){allocated=false;ptr=contents.byteOffset;}else {if(position>0||position+length<contents.length){if(contents.subarray){contents=contents.subarray(position,position+length);}else {contents=Array.prototype.slice.call(contents,position,position+length);}}allocated=true;ptr=mmapAlloc();if(!ptr){throw new FS.ErrnoError(48)}HEAP8.set(contents,ptr);}return {ptr:ptr,allocated:allocated}},msync(stream,buffer,offset,length,mmapFlags){MEMFS.stream_ops.write(stream,buffer,0,length,offset,false);return 0}}};var asyncLoad=(url,onload,onerror,noRunDep)=>{var dep=getUniqueRunDependency(`al ${url}`);readAsync(url,arrayBuffer=>{onload(new Uint8Array(arrayBuffer));if(dep)removeRunDependency();},event=>{if(onerror){onerror();}else {throw `Loading data file "${url}" failed.`}});if(dep)addRunDependency();};var FS_createDataFile=(parent,name,fileData,canRead,canWrite,canOwn)=>{FS.createDataFile(parent,name,fileData,canRead,canWrite,canOwn);};var preloadPlugins=Module["preloadPlugins"]||[];var FS_handledByPreloadPlugin=(byteArray,fullname,finish,onerror)=>{if(typeof Browser!="undefined")Browser.init();var handled=false;preloadPlugins.forEach(plugin=>{if(handled)return;if(plugin["canHandle"](fullname)){plugin["handle"](byteArray,fullname,finish,onerror);handled=true;}});return handled};var FS_createPreloadedFile=(parent,name,url,canRead,canWrite,onload,onerror,dontCreateFile,canOwn,preFinish)=>{var fullname=name?PATH_FS.resolve(PATH.join2(parent,name)):parent;function processData(byteArray){function finish(byteArray){preFinish?.();if(!dontCreateFile){FS_createDataFile(parent,name,byteArray,canRead,canWrite,canOwn);}onload?.();removeRunDependency();}if(FS_handledByPreloadPlugin(byteArray,fullname,finish,()=>{onerror?.();removeRunDependency();})){return}finish(byteArray);}addRunDependency();if(typeof url=="string"){asyncLoad(url,processData,onerror);}else {processData(url);}};var FS_modeStringToFlags=str=>{var flagModes={"r":0,"r+":2,"w":512|64|1,"w+":512|64|2,"a":1024|64|1,"a+":1024|64|2};var flags=flagModes[str];if(typeof flags=="undefined"){throw new Error(`Unknown file open mode: ${str}`)}return flags};var FS_getMode=(canRead,canWrite)=>{var mode=0;if(canRead)mode|=292|73;if(canWrite)mode|=146;return mode};var FS={root:null,mounts:[],devices:{},streams:[],nextInode:1,nameTable:null,currentPath:"/",initialized:false,ignorePermissions:true,ErrnoError:class{constructor(errno){this.name="ErrnoError";this.errno=errno;}},genericErrors:{},filesystems:null,syncFSRequests:0,FSStream:class{constructor(){this.shared={};}get object(){return this.node}set object(val){this.node=val;}get isRead(){return (this.flags&2097155)!==1}get isWrite(){return (this.flags&2097155)!==0}get isAppend(){return this.flags&1024}get flags(){return this.shared.flags}set flags(val){this.shared.flags=val;}get position(){return this.shared.position}set position(val){this.shared.position=val;}},FSNode:class{constructor(parent,name,mode,rdev){if(!parent){parent=this;}this.parent=parent;this.mount=parent.mount;this.mounted=null;this.id=FS.nextInode++;this.name=name;this.mode=mode;this.node_ops={};this.stream_ops={};this.rdev=rdev;this.readMode=292|73;this.writeMode=146;}get read(){return (this.mode&this.readMode)===this.readMode}set read(val){val?this.mode|=this.readMode:this.mode&=~this.readMode;}get write(){return (this.mode&this.writeMode)===this.writeMode}set write(val){val?this.mode|=this.writeMode:this.mode&=~this.writeMode;}get isFolder(){return FS.isDir(this.mode)}get isDevice(){return FS.isChrdev(this.mode)}},lookupPath(path,opts={}){path=PATH_FS.resolve(path);if(!path)return {path:"",node:null};var defaults={follow_mount:true,recurse_count:0};opts=Object.assign(defaults,opts);if(opts.recurse_count>8){throw new FS.ErrnoError(32)}var parts=path.split("/").filter(p=>!!p);var current=FS.root;var current_path="/";for(var i=0;i<parts.length;i++){var islast=i===parts.length-1;if(islast&&opts.parent){break}current=FS.lookupNode(current,parts[i]);current_path=PATH.join2(current_path,parts[i]);if(FS.isMountpoint(current)){if(!islast||islast&&opts.follow_mount){current=current.mounted.root;}}if(!islast||opts.follow){var count=0;while(FS.isLink(current.mode)){var link=FS.readlink(current_path);current_path=PATH_FS.resolve(PATH.dirname(current_path),link);var lookup=FS.lookupPath(current_path,{recurse_count:opts.recurse_count+1});current=lookup.node;if(count++>40){throw new FS.ErrnoError(32)}}}}return {path:current_path,node:current}},getPath(node){var path;while(true){if(FS.isRoot(node)){var mount=node.mount.mountpoint;if(!path)return mount;return mount[mount.length-1]!=="/"?`${mount}/${path}`:mount+path}path=path?`${node.name}/${path}`:node.name;node=node.parent;}},hashName(parentid,name){var hash=0;for(var i=0;i<name.length;i++){hash=(hash<<5)-hash+name.charCodeAt(i)|0;}return (parentid+hash>>>0)%FS.nameTable.length},hashAddNode(node){var hash=FS.hashName(node.parent.id,node.name);node.name_next=FS.nameTable[hash];FS.nameTable[hash]=node;},hashRemoveNode(node){var hash=FS.hashName(node.parent.id,node.name);if(FS.nameTable[hash]===node){FS.nameTable[hash]=node.name_next;}else {var current=FS.nameTable[hash];while(current){if(current.name_next===node){current.name_next=node.name_next;break}current=current.name_next;}}},lookupNode(parent,name){var errCode=FS.mayLookup(parent);if(errCode){throw new FS.ErrnoError(errCode)}var hash=FS.hashName(parent.id,name);for(var node=FS.nameTable[hash];node;node=node.name_next){var nodeName=node.name;if(node.parent.id===parent.id&&nodeName===name){return node}}return FS.lookup(parent,name)},createNode(parent,name,mode,rdev){var node=new FS.FSNode(parent,name,mode,rdev);FS.hashAddNode(node);return node},destroyNode(node){FS.hashRemoveNode(node);},isRoot(node){return node===node.parent},isMountpoint(node){return !!node.mounted},isFile(mode){return (mode&61440)===32768},isDir(mode){return (mode&61440)===16384},isLink(mode){return (mode&61440)===40960},isChrdev(mode){return (mode&61440)===8192},isBlkdev(mode){return (mode&61440)===24576},isFIFO(mode){return (mode&61440)===4096},isSocket(mode){return (mode&49152)===49152},flagsToPermissionString(flag){var perms=["r","w","rw"][flag&3];if(flag&512){perms+="w";}return perms},nodePermissions(node,perms){if(FS.ignorePermissions){return 0}if(perms.includes("r")&&!(node.mode&292)){return 2}else if(perms.includes("w")&&!(node.mode&146)){return 2}else if(perms.includes("x")&&!(node.mode&73)){return 2}return 0},mayLookup(dir){if(!FS.isDir(dir.mode))return 54;var errCode=FS.nodePermissions(dir,"x");if(errCode)return errCode;if(!dir.node_ops.lookup)return 2;return 0},mayCreate(dir,name){try{var node=FS.lookupNode(dir,name);return 20}catch(e){}return FS.nodePermissions(dir,"wx")},mayDelete(dir,name,isdir){var node;try{node=FS.lookupNode(dir,name);}catch(e){return e.errno}var errCode=FS.nodePermissions(dir,"wx");if(errCode){return errCode}if(isdir){if(!FS.isDir(node.mode)){return 54}if(FS.isRoot(node)||FS.getPath(node)===FS.cwd()){return 10}}else {if(FS.isDir(node.mode)){return 31}}return 0},mayOpen(node,flags){if(!node){return 44}if(FS.isLink(node.mode)){return 32}else if(FS.isDir(node.mode)){if(FS.flagsToPermissionString(flags)!=="r"||flags&512){return 31}}return FS.nodePermissions(node,FS.flagsToPermissionString(flags))},MAX_OPEN_FDS:4096,nextfd(){for(var fd=0;fd<=FS.MAX_OPEN_FDS;fd++){if(!FS.streams[fd]){return fd}}throw new FS.ErrnoError(33)},getStreamChecked(fd){var stream=FS.getStream(fd);if(!stream){throw new FS.ErrnoError(8)}return stream},getStream:fd=>FS.streams[fd],createStream(stream,fd=-1){stream=Object.assign(new FS.FSStream,stream);if(fd==-1){fd=FS.nextfd();}stream.fd=fd;FS.streams[fd]=stream;return stream},closeStream(fd){FS.streams[fd]=null;},dupStream(origStream,fd=-1){var stream=FS.createStream(origStream,fd);stream.stream_ops?.dup?.(stream);return stream},chrdev_stream_ops:{open(stream){var device=FS.getDevice(stream.node.rdev);stream.stream_ops=device.stream_ops;stream.stream_ops.open?.(stream);},llseek(){throw new FS.ErrnoError(70)}},major:dev=>dev>>8,minor:dev=>dev&255,makedev:(ma,mi)=>ma<<8|mi,registerDevice(dev,ops){FS.devices[dev]={stream_ops:ops};},getDevice:dev=>FS.devices[dev],getMounts(mount){var mounts=[];var check=[mount];while(check.length){var m=check.pop();mounts.push(m);check.push(...m.mounts);}return mounts},syncfs(populate,callback){if(typeof populate=="function"){callback=populate;populate=false;}FS.syncFSRequests++;if(FS.syncFSRequests>1){err(`warning: ${FS.syncFSRequests} FS.syncfs operations in flight at once, probably just doing extra work`);}var mounts=FS.getMounts(FS.root.mount);var completed=0;function doCallback(errCode){FS.syncFSRequests--;return callback(errCode)}function done(errCode){if(errCode){if(!done.errored){done.errored=true;return doCallback(errCode)}return}if(++completed>=mounts.length){doCallback(null);}}mounts.forEach(mount=>{if(!mount.type.syncfs){return done(null)}mount.type.syncfs(mount,populate,done);});},mount(type,opts,mountpoint){var root=mountpoint==="/";var pseudo=!mountpoint;var node;if(root&&FS.root){throw new FS.ErrnoError(10)}else if(!root&&!pseudo){var lookup=FS.lookupPath(mountpoint,{follow_mount:false});mountpoint=lookup.path;node=lookup.node;if(FS.isMountpoint(node)){throw new FS.ErrnoError(10)}if(!FS.isDir(node.mode)){throw new FS.ErrnoError(54)}}var mount={type:type,opts:opts,mountpoint:mountpoint,mounts:[]};var mountRoot=type.mount(mount);mountRoot.mount=mount;mount.root=mountRoot;if(root){FS.root=mountRoot;}else if(node){node.mounted=mount;if(node.mount){node.mount.mounts.push(mount);}}return mountRoot},unmount(mountpoint){var lookup=FS.lookupPath(mountpoint,{follow_mount:false});if(!FS.isMountpoint(lookup.node)){throw new FS.ErrnoError(28)}var node=lookup.node;var mount=node.mounted;var mounts=FS.getMounts(mount);Object.keys(FS.nameTable).forEach(hash=>{var current=FS.nameTable[hash];while(current){var next=current.name_next;if(mounts.includes(current.mount)){FS.destroyNode(current);}current=next;}});node.mounted=null;var idx=node.mount.mounts.indexOf(mount);node.mount.mounts.splice(idx,1);},lookup(parent,name){return parent.node_ops.lookup(parent,name)},mknod(path,mode,dev){var lookup=FS.lookupPath(path,{parent:true});var parent=lookup.node;var name=PATH.basename(path);if(!name||name==="."||name===".."){throw new FS.ErrnoError(28)}var errCode=FS.mayCreate(parent,name);if(errCode){throw new FS.ErrnoError(errCode)}if(!parent.node_ops.mknod){throw new FS.ErrnoError(63)}return parent.node_ops.mknod(parent,name,mode,dev)},create(path,mode){mode=mode!==undefined?mode:438;mode&=4095;mode|=32768;return FS.mknod(path,mode,0)},mkdir(path,mode){mode=mode!==undefined?mode:511;mode&=511|512;mode|=16384;return FS.mknod(path,mode,0)},mkdirTree(path,mode){var dirs=path.split("/");var d="";for(var i=0;i<dirs.length;++i){if(!dirs[i])continue;d+="/"+dirs[i];try{FS.mkdir(d,mode);}catch(e){if(e.errno!=20)throw e}}},mkdev(path,mode,dev){if(typeof dev=="undefined"){dev=mode;mode=438;}mode|=8192;return FS.mknod(path,mode,dev)},symlink(oldpath,newpath){if(!PATH_FS.resolve(oldpath)){throw new FS.ErrnoError(44)}var lookup=FS.lookupPath(newpath,{parent:true});var parent=lookup.node;if(!parent){throw new FS.ErrnoError(44)}var newname=PATH.basename(newpath);var errCode=FS.mayCreate(parent,newname);if(errCode){throw new FS.ErrnoError(errCode)}if(!parent.node_ops.symlink){throw new FS.ErrnoError(63)}return parent.node_ops.symlink(parent,newname,oldpath)},rename(old_path,new_path){var old_dirname=PATH.dirname(old_path);var new_dirname=PATH.dirname(new_path);var old_name=PATH.basename(old_path);var new_name=PATH.basename(new_path);var lookup,old_dir,new_dir;lookup=FS.lookupPath(old_path,{parent:true});old_dir=lookup.node;lookup=FS.lookupPath(new_path,{parent:true});new_dir=lookup.node;if(!old_dir||!new_dir)throw new FS.ErrnoError(44);if(old_dir.mount!==new_dir.mount){throw new FS.ErrnoError(75)}var old_node=FS.lookupNode(old_dir,old_name);var relative=PATH_FS.relative(old_path,new_dirname);if(relative.charAt(0)!=="."){throw new FS.ErrnoError(28)}relative=PATH_FS.relative(new_path,old_dirname);if(relative.charAt(0)!=="."){throw new FS.ErrnoError(55)}var new_node;try{new_node=FS.lookupNode(new_dir,new_name);}catch(e){}if(old_node===new_node){return}var isdir=FS.isDir(old_node.mode);var errCode=FS.mayDelete(old_dir,old_name,isdir);if(errCode){throw new FS.ErrnoError(errCode)}errCode=new_node?FS.mayDelete(new_dir,new_name,isdir):FS.mayCreate(new_dir,new_name);if(errCode){throw new FS.ErrnoError(errCode)}if(!old_dir.node_ops.rename){throw new FS.ErrnoError(63)}if(FS.isMountpoint(old_node)||new_node&&FS.isMountpoint(new_node)){throw new FS.ErrnoError(10)}if(new_dir!==old_dir){errCode=FS.nodePermissions(old_dir,"w");if(errCode){throw new FS.ErrnoError(errCode)}}FS.hashRemoveNode(old_node);try{old_dir.node_ops.rename(old_node,new_dir,new_name);}catch(e){throw e}finally{FS.hashAddNode(old_node);}},rmdir(path){var lookup=FS.lookupPath(path,{parent:true});var parent=lookup.node;var name=PATH.basename(path);var node=FS.lookupNode(parent,name);var errCode=FS.mayDelete(parent,name,true);if(errCode){throw new FS.ErrnoError(errCode)}if(!parent.node_ops.rmdir){throw new FS.ErrnoError(63)}if(FS.isMountpoint(node)){throw new FS.ErrnoError(10)}parent.node_ops.rmdir(parent,name);FS.destroyNode(node);},readdir(path){var lookup=FS.lookupPath(path,{follow:true});var node=lookup.node;if(!node.node_ops.readdir){throw new FS.ErrnoError(54)}return node.node_ops.readdir(node)},unlink(path){var lookup=FS.lookupPath(path,{parent:true});var parent=lookup.node;if(!parent){throw new FS.ErrnoError(44)}var name=PATH.basename(path);var node=FS.lookupNode(parent,name);var errCode=FS.mayDelete(parent,name,false);if(errCode){throw new FS.ErrnoError(errCode)}if(!parent.node_ops.unlink){throw new FS.ErrnoError(63)}if(FS.isMountpoint(node)){throw new FS.ErrnoError(10)}parent.node_ops.unlink(parent,name);FS.destroyNode(node);},readlink(path){var lookup=FS.lookupPath(path);var link=lookup.node;if(!link){throw new FS.ErrnoError(44)}if(!link.node_ops.readlink){throw new FS.ErrnoError(28)}return PATH_FS.resolve(FS.getPath(link.parent),link.node_ops.readlink(link))},stat(path,dontFollow){var lookup=FS.lookupPath(path,{follow:!dontFollow});var node=lookup.node;if(!node){throw new FS.ErrnoError(44)}if(!node.node_ops.getattr){throw new FS.ErrnoError(63)}return node.node_ops.getattr(node)},lstat(path){return FS.stat(path,true)},chmod(path,mode,dontFollow){var node;if(typeof path=="string"){var lookup=FS.lookupPath(path,{follow:!dontFollow});node=lookup.node;}else {node=path;}if(!node.node_ops.setattr){throw new FS.ErrnoError(63)}node.node_ops.setattr(node,{mode:mode&4095|node.mode&-4096,timestamp:Date.now()});},lchmod(path,mode){FS.chmod(path,mode,true);},fchmod(fd,mode){var stream=FS.getStreamChecked(fd);FS.chmod(stream.node,mode);},chown(path,uid,gid,dontFollow){var node;if(typeof path=="string"){var lookup=FS.lookupPath(path,{follow:!dontFollow});node=lookup.node;}else {node=path;}if(!node.node_ops.setattr){throw new FS.ErrnoError(63)}node.node_ops.setattr(node,{timestamp:Date.now()});},lchown(path,uid,gid){FS.chown(path,uid,gid,true);},fchown(fd,uid,gid){var stream=FS.getStreamChecked(fd);FS.chown(stream.node,uid,gid);},truncate(path,len){if(len<0){throw new FS.ErrnoError(28)}var node;if(typeof path=="string"){var lookup=FS.lookupPath(path,{follow:true});node=lookup.node;}else {node=path;}if(!node.node_ops.setattr){throw new FS.ErrnoError(63)}if(FS.isDir(node.mode)){throw new FS.ErrnoError(31)}if(!FS.isFile(node.mode)){throw new FS.ErrnoError(28)}var errCode=FS.nodePermissions(node,"w");if(errCode){throw new FS.ErrnoError(errCode)}node.node_ops.setattr(node,{size:len,timestamp:Date.now()});},ftruncate(fd,len){var stream=FS.getStreamChecked(fd);if((stream.flags&2097155)===0){throw new FS.ErrnoError(28)}FS.truncate(stream.node,len);},utime(path,atime,mtime){var lookup=FS.lookupPath(path,{follow:true});var node=lookup.node;node.node_ops.setattr(node,{timestamp:Math.max(atime,mtime)});},open(path,flags,mode){if(path===""){throw new FS.ErrnoError(44)}flags=typeof flags=="string"?FS_modeStringToFlags(flags):flags;mode=typeof mode=="undefined"?438:mode;if(flags&64){mode=mode&4095|32768;}else {mode=0;}var node;if(typeof path=="object"){node=path;}else {path=PATH.normalize(path);try{var lookup=FS.lookupPath(path,{follow:!(flags&131072)});node=lookup.node;}catch(e){}}var created=false;if(flags&64){if(node){if(flags&128){throw new FS.ErrnoError(20)}}else {node=FS.mknod(path,mode,0);created=true;}}if(!node){throw new FS.ErrnoError(44)}if(FS.isChrdev(node.mode)){flags&=-513;}if(flags&65536&&!FS.isDir(node.mode)){throw new FS.ErrnoError(54)}if(!created){var errCode=FS.mayOpen(node,flags);if(errCode){throw new FS.ErrnoError(errCode)}}if(flags&512&&!created){FS.truncate(node,0);}flags&=-131713;var stream=FS.createStream({node:node,path:FS.getPath(node),flags:flags,seekable:true,position:0,stream_ops:node.stream_ops,ungotten:[],error:false});if(stream.stream_ops.open){stream.stream_ops.open(stream);}if(Module["logReadFiles"]&&!(flags&1)){if(!FS.readFiles)FS.readFiles={};if(!(path in FS.readFiles)){FS.readFiles[path]=1;}}return stream},close(stream){if(FS.isClosed(stream)){throw new FS.ErrnoError(8)}if(stream.getdents)stream.getdents=null;try{if(stream.stream_ops.close){stream.stream_ops.close(stream);}}catch(e){throw e}finally{FS.closeStream(stream.fd);}stream.fd=null;},isClosed(stream){return stream.fd===null},llseek(stream,offset,whence){if(FS.isClosed(stream)){throw new FS.ErrnoError(8)}if(!stream.seekable||!stream.stream_ops.llseek){throw new FS.ErrnoError(70)}if(whence!=0&&whence!=1&&whence!=2){throw new FS.ErrnoError(28)}stream.position=stream.stream_ops.llseek(stream,offset,whence);stream.ungotten=[];return stream.position},read(stream,buffer,offset,length,position){if(length<0||position<0){throw new FS.ErrnoError(28)}if(FS.isClosed(stream)){throw new FS.ErrnoError(8)}if((stream.flags&2097155)===1){throw new FS.ErrnoError(8)}if(FS.isDir(stream.node.mode)){throw new FS.ErrnoError(31)}if(!stream.stream_ops.read){throw new FS.ErrnoError(28)}var seeking=typeof position!="undefined";if(!seeking){position=stream.position;}else if(!stream.seekable){throw new FS.ErrnoError(70)}var bytesRead=stream.stream_ops.read(stream,buffer,offset,length,position);if(!seeking)stream.position+=bytesRead;return bytesRead},write(stream,buffer,offset,length,position,canOwn){if(length<0||position<0){throw new FS.ErrnoError(28)}if(FS.isClosed(stream)){throw new FS.ErrnoError(8)}if((stream.flags&2097155)===0){throw new FS.ErrnoError(8)}if(FS.isDir(stream.node.mode)){throw new FS.ErrnoError(31)}if(!stream.stream_ops.write){throw new FS.ErrnoError(28)}if(stream.seekable&&stream.flags&1024){FS.llseek(stream,0,2);}var seeking=typeof position!="undefined";if(!seeking){position=stream.position;}else if(!stream.seekable){throw new FS.ErrnoError(70)}var bytesWritten=stream.stream_ops.write(stream,buffer,offset,length,position,canOwn);if(!seeking)stream.position+=bytesWritten;return bytesWritten},allocate(stream,offset,length){if(FS.isClosed(stream)){throw new FS.ErrnoError(8)}if(offset<0||length<=0){throw new FS.ErrnoError(28)}if((stream.flags&2097155)===0){throw new FS.ErrnoError(8)}if(!FS.isFile(stream.node.mode)&&!FS.isDir(stream.node.mode)){throw new FS.ErrnoError(43)}if(!stream.stream_ops.allocate){throw new FS.ErrnoError(138)}stream.stream_ops.allocate(stream,offset,length);},mmap(stream,length,position,prot,flags){if((prot&2)!==0&&(flags&2)===0&&(stream.flags&2097155)!==2){throw new FS.ErrnoError(2)}if((stream.flags&2097155)===1){throw new FS.ErrnoError(2)}if(!stream.stream_ops.mmap){throw new FS.ErrnoError(43)}return stream.stream_ops.mmap(stream,length,position,prot,flags)},msync(stream,buffer,offset,length,mmapFlags){if(!stream.stream_ops.msync){return 0}return stream.stream_ops.msync(stream,buffer,offset,length,mmapFlags)},ioctl(stream,cmd,arg){if(!stream.stream_ops.ioctl){throw new FS.ErrnoError(59)}return stream.stream_ops.ioctl(stream,cmd,arg)},readFile(path,opts={}){opts.flags=opts.flags||0;opts.encoding=opts.encoding||"binary";if(opts.encoding!=="utf8"&&opts.encoding!=="binary"){throw new Error(`Invalid encoding type "${opts.encoding}"`)}var ret;var stream=FS.open(path,opts.flags);var stat=FS.stat(path);var length=stat.size;var buf=new Uint8Array(length);FS.read(stream,buf,0,length,0);if(opts.encoding==="utf8"){ret=UTF8ArrayToString(buf,0);}else if(opts.encoding==="binary"){ret=buf;}FS.close(stream);return ret},writeFile(path,data,opts={}){opts.flags=opts.flags||577;var stream=FS.open(path,opts.flags,opts.mode);if(typeof data=="string"){var buf=new Uint8Array(lengthBytesUTF8(data)+1);var actualNumBytes=stringToUTF8Array(data,buf,0,buf.length);FS.write(stream,buf,0,actualNumBytes,undefined,opts.canOwn);}else if(ArrayBuffer.isView(data)){FS.write(stream,data,0,data.byteLength,undefined,opts.canOwn);}else {throw new Error("Unsupported data type")}FS.close(stream);},cwd:()=>FS.currentPath,chdir(path){var lookup=FS.lookupPath(path,{follow:true});if(lookup.node===null){throw new FS.ErrnoError(44)}if(!FS.isDir(lookup.node.mode)){throw new FS.ErrnoError(54)}var errCode=FS.nodePermissions(lookup.node,"x");if(errCode){throw new FS.ErrnoError(errCode)}FS.currentPath=lookup.path;},createDefaultDirectories(){FS.mkdir("/tmp");FS.mkdir("/home");FS.mkdir("/home/web_user");},createDefaultDevices(){FS.mkdir("/dev");FS.registerDevice(FS.makedev(1,3),{read:()=>0,write:(stream,buffer,offset,length,pos)=>length});FS.mkdev("/dev/null",FS.makedev(1,3));TTY.register(FS.makedev(5,0),TTY.default_tty_ops);TTY.register(FS.makedev(6,0),TTY.default_tty1_ops);FS.mkdev("/dev/tty",FS.makedev(5,0));FS.mkdev("/dev/tty1",FS.makedev(6,0));var randomBuffer=new Uint8Array(1024),randomLeft=0;var randomByte=()=>{if(randomLeft===0){randomLeft=randomFill(randomBuffer).byteLength;}return randomBuffer[--randomLeft]};FS.createDevice("/dev","random",randomByte);FS.createDevice("/dev","urandom",randomByte);FS.mkdir("/dev/shm");FS.mkdir("/dev/shm/tmp");},createSpecialDirectories(){FS.mkdir("/proc");var proc_self=FS.mkdir("/proc/self");FS.mkdir("/proc/self/fd");FS.mount({mount(){var node=FS.createNode(proc_self,"fd",16384|511,73);node.node_ops={lookup(parent,name){var fd=+name;var stream=FS.getStreamChecked(fd);var ret={parent:null,mount:{mountpoint:"fake"},node_ops:{readlink:()=>stream.path}};ret.parent=ret;return ret}};return node}},{},"/proc/self/fd");},createStandardStreams(){if(Module["stdin"]){FS.createDevice("/dev","stdin",Module["stdin"]);}else {FS.symlink("/dev/tty","/dev/stdin");}if(Module["stdout"]){FS.createDevice("/dev","stdout",null,Module["stdout"]);}else {FS.symlink("/dev/tty","/dev/stdout");}if(Module["stderr"]){FS.createDevice("/dev","stderr",null,Module["stderr"]);}else {FS.symlink("/dev/tty1","/dev/stderr");}FS.open("/dev/stdin",0);FS.open("/dev/stdout",1);FS.open("/dev/stderr",1);},staticInit(){[44].forEach(code=>{FS.genericErrors[code]=new FS.ErrnoError(code);FS.genericErrors[code].stack="<generic error, no stack>";});FS.nameTable=new Array(4096);FS.mount(MEMFS,{},"/");FS.createDefaultDirectories();FS.createDefaultDevices();FS.createSpecialDirectories();FS.filesystems={"MEMFS":MEMFS};},init(input,output,error){FS.init.initialized=true;Module["stdin"]=input||Module["stdin"];Module["stdout"]=output||Module["stdout"];Module["stderr"]=error||Module["stderr"];FS.createStandardStreams();},quit(){FS.init.initialized=false;for(var i=0;i<FS.streams.length;i++){var stream=FS.streams[i];if(!stream){continue}FS.close(stream);}},findObject(path,dontResolveLastLink){var ret=FS.analyzePath(path,dontResolveLastLink);if(!ret.exists){return null}return ret.object},analyzePath(path,dontResolveLastLink){try{var lookup=FS.lookupPath(path,{follow:!dontResolveLastLink});path=lookup.path;}catch(e){}var ret={isRoot:false,exists:false,error:0,name:null,path:null,object:null,parentExists:false,parentPath:null,parentObject:null};try{var lookup=FS.lookupPath(path,{parent:true});ret.parentExists=true;ret.parentPath=lookup.path;ret.parentObject=lookup.node;ret.name=PATH.basename(path);lookup=FS.lookupPath(path,{follow:!dontResolveLastLink});ret.exists=true;ret.path=lookup.path;ret.object=lookup.node;ret.name=lookup.node.name;ret.isRoot=lookup.path==="/";}catch(e){ret.error=e.errno;}return ret},createPath(parent,path,canRead,canWrite){parent=typeof parent=="string"?parent:FS.getPath(parent);var parts=path.split("/").reverse();while(parts.length){var part=parts.pop();if(!part)continue;var current=PATH.join2(parent,part);try{FS.mkdir(current);}catch(e){}parent=current;}return current},createFile(parent,name,properties,canRead,canWrite){var path=PATH.join2(typeof parent=="string"?parent:FS.getPath(parent),name);var mode=FS_getMode(canRead,canWrite);return FS.create(path,mode)},createDataFile(parent,name,data,canRead,canWrite,canOwn){var path=name;if(parent){parent=typeof parent=="string"?parent:FS.getPath(parent);path=name?PATH.join2(parent,name):parent;}var mode=FS_getMode(canRead,canWrite);var node=FS.create(path,mode);if(data){if(typeof data=="string"){var arr=new Array(data.length);for(var i=0,len=data.length;i<len;++i)arr[i]=data.charCodeAt(i);data=arr;}FS.chmod(node,mode|146);var stream=FS.open(node,577);FS.write(stream,data,0,data.length,0,canOwn);FS.close(stream);FS.chmod(node,mode);}},createDevice(parent,name,input,output){var path=PATH.join2(typeof parent=="string"?parent:FS.getPath(parent),name);var mode=FS_getMode(!!input,!!output);if(!FS.createDevice.major)FS.createDevice.major=64;var dev=FS.makedev(FS.createDevice.major++,0);FS.registerDevice(dev,{open(stream){stream.seekable=false;},close(stream){if(output?.buffer?.length){output(10);}},read(stream,buffer,offset,length,pos){var bytesRead=0;for(var i=0;i<length;i++){var result;try{result=input();}catch(e){throw new FS.ErrnoError(29)}if(result===undefined&&bytesRead===0){throw new FS.ErrnoError(6)}if(result===null||result===undefined)break;bytesRead++;buffer[offset+i]=result;}if(bytesRead){stream.node.timestamp=Date.now();}return bytesRead},write(stream,buffer,offset,length,pos){for(var i=0;i<length;i++){try{output(buffer[offset+i]);}catch(e){throw new FS.ErrnoError(29)}}if(length){stream.node.timestamp=Date.now();}return i}});return FS.mkdev(path,mode,dev)},forceLoadFile(obj){if(obj.isDevice||obj.isFolder||obj.link||obj.contents)return true;if(typeof XMLHttpRequest!="undefined"){throw new Error("Lazy loading should have been performed (contents set) in createLazyFile, but it was not. Lazy loading only works in web workers. Use --embed-file or --preload-file in emcc on the main thread.")}else if(read_){try{obj.contents=intArrayFromString(read_(obj.url),true);obj.usedBytes=obj.contents.length;}catch(e){throw new FS.ErrnoError(29)}}else {throw new Error("Cannot load without read() or XMLHttpRequest.")}},createLazyFile(parent,name,url,canRead,canWrite){class LazyUint8Array{constructor(){this.lengthKnown=false;this.chunks=[];}get(idx){if(idx>this.length-1||idx<0){return undefined}var chunkOffset=idx%this.chunkSize;var chunkNum=idx/this.chunkSize|0;return this.getter(chunkNum)[chunkOffset]}setDataGetter(getter){this.getter=getter;}cacheLength(){var xhr=new XMLHttpRequest;xhr.open("HEAD",url,false);xhr.send(null);if(!(xhr.status>=200&&xhr.status<300||xhr.status===304))throw new Error("Couldn't load "+url+". Status: "+xhr.status);var datalength=Number(xhr.getResponseHeader("Content-length"));var header;var hasByteServing=(header=xhr.getResponseHeader("Accept-Ranges"))&&header==="bytes";var usesGzip=(header=xhr.getResponseHeader("Content-Encoding"))&&header==="gzip";var chunkSize=1024*1024;if(!hasByteServing)chunkSize=datalength;var doXHR=(from,to)=>{if(from>to)throw new Error("invalid range ("+from+", "+to+") or no bytes requested!");if(to>datalength-1)throw new Error("only "+datalength+" bytes available! programmer error!");var xhr=new XMLHttpRequest;xhr.open("GET",url,false);if(datalength!==chunkSize)xhr.setRequestHeader("Range","bytes="+from+"-"+to);xhr.responseType="arraybuffer";if(xhr.overrideMimeType){xhr.overrideMimeType("text/plain; charset=x-user-defined");}xhr.send(null);if(!(xhr.status>=200&&xhr.status<300||xhr.status===304))throw new Error("Couldn't load "+url+". Status: "+xhr.status);if(xhr.response!==undefined){return new Uint8Array(xhr.response||[])}return intArrayFromString(xhr.responseText||"")};var lazyArray=this;lazyArray.setDataGetter(chunkNum=>{var start=chunkNum*chunkSize;var end=(chunkNum+1)*chunkSize-1;end=Math.min(end,datalength-1);if(typeof lazyArray.chunks[chunkNum]=="undefined"){lazyArray.chunks[chunkNum]=doXHR(start,end);}if(typeof lazyArray.chunks[chunkNum]=="undefined")throw new Error("doXHR failed!");return lazyArray.chunks[chunkNum]});if(usesGzip||!datalength){chunkSize=datalength=1;datalength=this.getter(0).length;chunkSize=datalength;out("LazyFiles on gzip forces download of the whole file when length is accessed");}this._length=datalength;this._chunkSize=chunkSize;this.lengthKnown=true;}get length(){if(!this.lengthKnown){this.cacheLength();}return this._length}get chunkSize(){if(!this.lengthKnown){this.cacheLength();}return this._chunkSize}}if(typeof XMLHttpRequest!="undefined"){if(!ENVIRONMENT_IS_WORKER)throw "Cannot do synchronous binary XHRs outside webworkers in modern browsers. Use --embed-file or --preload-file in emcc";var lazyArray=new LazyUint8Array;var properties={isDevice:false,contents:lazyArray};}else {var properties={isDevice:false,url:url};}var node=FS.createFile(parent,name,properties,canRead,canWrite);if(properties.contents){node.contents=properties.contents;}else if(properties.url){node.contents=null;node.url=properties.url;}Object.defineProperties(node,{usedBytes:{get:function(){return this.contents.length}}});var stream_ops={};var keys=Object.keys(node.stream_ops);keys.forEach(key=>{var fn=node.stream_ops[key];stream_ops[key]=(...args)=>{FS.forceLoadFile(node);return fn(...args)};});function writeChunks(stream,buffer,offset,length,position){var contents=stream.node.contents;if(position>=contents.length)return 0;var size=Math.min(contents.length-position,length);if(contents.slice){for(var i=0;i<size;i++){buffer[offset+i]=contents[position+i];}}else {for(var i=0;i<size;i++){buffer[offset+i]=contents.get(position+i);}}return size}stream_ops.read=(stream,buffer,offset,length,position)=>{FS.forceLoadFile(node);return writeChunks(stream,buffer,offset,length,position)};stream_ops.mmap=(stream,length,position,prot,flags)=>{FS.forceLoadFile(node);var ptr=mmapAlloc();if(!ptr){throw new FS.ErrnoError(48)}writeChunks(stream,HEAP8,ptr,length,position);return {ptr:ptr,allocated:true}};node.stream_ops=stream_ops;return node}};var UTF8ToString=(ptr,maxBytesToRead)=>ptr?UTF8ArrayToString(HEAPU8,ptr,maxBytesToRead):"";var SYSCALLS={DEFAULT_POLLMASK:5,calculateAt(dirfd,path,allowEmpty){if(PATH.isAbs(path)){return path}var dir;if(dirfd===-100){dir=FS.cwd();}else {var dirstream=SYSCALLS.getStreamFromFD(dirfd);dir=dirstream.path;}if(path.length==0){if(!allowEmpty){throw new FS.ErrnoError(44)}return dir}return PATH.join2(dir,path)},doStat(func,path,buf){var stat=func(path);HEAP32[buf>>2]=stat.dev;HEAP32[buf+4>>2]=stat.mode;HEAPU32[buf+8>>2]=stat.nlink;HEAP32[buf+12>>2]=stat.uid;HEAP32[buf+16>>2]=stat.gid;HEAP32[buf+20>>2]=stat.rdev;HEAP64[buf+24>>3]=BigInt(stat.size);HEAP32[buf+32>>2]=4096;HEAP32[buf+36>>2]=stat.blocks;var atime=stat.atime.getTime();var mtime=stat.mtime.getTime();var ctime=stat.ctime.getTime();HEAP64[buf+40>>3]=BigInt(Math.floor(atime/1e3));HEAPU32[buf+48>>2]=atime%1e3*1e3;HEAP64[buf+56>>3]=BigInt(Math.floor(mtime/1e3));HEAPU32[buf+64>>2]=mtime%1e3*1e3;HEAP64[buf+72>>3]=BigInt(Math.floor(ctime/1e3));HEAPU32[buf+80>>2]=ctime%1e3*1e3;HEAP64[buf+88>>3]=BigInt(stat.ino);return 0},doMsync(addr,stream,len,flags,offset){if(!FS.isFile(stream.node.mode)){throw new FS.ErrnoError(43)}if(flags&2){return 0}var buffer=HEAPU8.slice(addr,addr+len);FS.msync(stream,buffer,offset,len,flags);},varargs:undefined,get(){var ret=HEAP32[+SYSCALLS.varargs>>2];SYSCALLS.varargs+=4;return ret},getp(){return SYSCALLS.get()},getStr(ptr){var ret=UTF8ToString(ptr);return ret},getStreamFromFD(fd){var stream=FS.getStreamChecked(fd);return stream}};function _fd_close(fd){try{var stream=SYSCALLS.getStreamFromFD(fd);FS.close(stream);return 0}catch(e){if(typeof FS=="undefined"||!(e.name==="ErrnoError"))throw e;return e.errno}}var doReadv=(stream,iov,iovcnt,offset)=>{var ret=0;for(var i=0;i<iovcnt;i++){var ptr=HEAPU32[iov>>2];var len=HEAPU32[iov+4>>2];iov+=8;var curr=FS.read(stream,HEAP8,ptr,len,offset);if(curr<0)return  -1;ret+=curr;if(curr<len)break;}return ret};function _fd_read(fd,iov,iovcnt,pnum){try{var stream=SYSCALLS.getStreamFromFD(fd);var num=doReadv(stream,iov,iovcnt);HEAPU32[pnum>>2]=num;return 0}catch(e){if(typeof FS=="undefined"||!(e.name==="ErrnoError"))throw e;return e.errno}}function _fd_seek(fd,offset,whence,newOffset){offset=bigintToI53Checked(offset);try{if(isNaN(offset))return 61;var stream=SYSCALLS.getStreamFromFD(fd);FS.llseek(stream,offset,whence);HEAP64[newOffset>>3]=BigInt(stream.position);if(stream.getdents&&offset===0&&whence===0)stream.getdents=null;return 0}catch(e){if(typeof FS=="undefined"||!(e.name==="ErrnoError"))throw e;return e.errno}}var doWritev=(stream,iov,iovcnt,offset)=>{var ret=0;for(var i=0;i<iovcnt;i++){var ptr=HEAPU32[iov>>2];var len=HEAPU32[iov+4>>2];iov+=8;var curr=FS.write(stream,HEAP8,ptr,len,offset);if(curr<0)return  -1;ret+=curr;}return ret};function _fd_write(fd,iov,iovcnt,pnum){try{var stream=SYSCALLS.getStreamFromFD(fd);var num=doWritev(stream,iov,iovcnt);HEAPU32[pnum>>2]=num;return 0}catch(e){if(typeof FS=="undefined"||!(e.name==="ErrnoError"))throw e;return e.errno}}var _proc_exit=code=>{EXITSTATUS=code;quit_(code,new ExitStatus(code));};var exitJS=(status,implicit)=>{EXITSTATUS=status;_proc_exit(status);};var handleException=e=>{if(e instanceof ExitStatus||e=="unwind"){return EXITSTATUS}quit_(1,e);};var runAndAbortIfError=func=>{try{return func()}catch(e){abort(e);}};var maybeExit=()=>{};var callUserCallback=func=>{if(ABORT){return}try{func();maybeExit();}catch(e){handleException(e);}};var Asyncify={instrumentWasmImports(imports){var importPattern=/^(invoke_.*|__asyncjs__.*)$/;for(let[x,original]of Object.entries(imports)){original.sig;if(typeof original=="function"){original.isAsync||importPattern.test(x);}}},instrumentWasmExports(exports){var ret={};for(let[x,original]of Object.entries(exports)){if(typeof original=="function"){ret[x]=(...args)=>{Asyncify.exportCallStack.push(x);try{return original(...args)}finally{if(!ABORT){Asyncify.exportCallStack.pop();Asyncify.maybeStopUnwind();}}};}else {ret[x]=original;}}return ret},State:{Normal:0,Unwinding:1,Rewinding:2,Disabled:3},state:0,StackSize:4096,currData:null,handleSleepReturnValue:0,exportCallStack:[],callStackNameToId:{},callStackIdToName:{},callStackId:0,asyncPromiseHandlers:null,sleepCallbacks:[],getCallStackId(funcName){var id=Asyncify.callStackNameToId[funcName];if(id===undefined){id=Asyncify.callStackId++;Asyncify.callStackNameToId[funcName]=id;Asyncify.callStackIdToName[id]=funcName;}return id},maybeStopUnwind(){if(Asyncify.currData&&Asyncify.state===Asyncify.State.Unwinding&&Asyncify.exportCallStack.length===0){Asyncify.state=Asyncify.State.Normal;runAndAbortIfError(_asyncify_stop_unwind);if(typeof Fibers!="undefined"){Fibers.trampoline();}}},whenDone(){return new Promise((resolve,reject)=>{Asyncify.asyncPromiseHandlers={resolve:resolve,reject:reject};})},allocateData(){var ptr=_malloc(12+Asyncify.StackSize);Asyncify.setDataHeader(ptr,ptr+12,Asyncify.StackSize);Asyncify.setDataRewindFunc(ptr);return ptr},setDataHeader(ptr,stack,stackSize){HEAPU32[ptr>>2]=stack;HEAPU32[ptr+4>>2]=stack+stackSize;},setDataRewindFunc(ptr){var bottomOfCallStack=Asyncify.exportCallStack[0];var rewindId=Asyncify.getCallStackId(bottomOfCallStack);HEAP32[ptr+8>>2]=rewindId;},getDataRewindFunc(ptr){var id=HEAP32[ptr+8>>2];var name=Asyncify.callStackIdToName[id];var func=wasmExports[name];return func},doRewind(ptr){var start=Asyncify.getDataRewindFunc(ptr);return start()},handleSleep(startAsync){if(ABORT)return;if(Asyncify.state===Asyncify.State.Normal){var reachedCallback=false;var reachedAfterCallback=false;startAsync((handleSleepReturnValue=0)=>{if(ABORT)return;Asyncify.handleSleepReturnValue=handleSleepReturnValue;reachedCallback=true;if(!reachedAfterCallback){return}Asyncify.state=Asyncify.State.Rewinding;runAndAbortIfError(()=>_asyncify_start_rewind(Asyncify.currData));if(typeof Browser!="undefined"&&Browser.mainLoop.func){Browser.mainLoop.resume();}var asyncWasmReturnValue,isError=false;try{asyncWasmReturnValue=Asyncify.doRewind(Asyncify.currData);}catch(err){asyncWasmReturnValue=err;isError=true;}var handled=false;if(!Asyncify.currData){var asyncPromiseHandlers=Asyncify.asyncPromiseHandlers;if(asyncPromiseHandlers){Asyncify.asyncPromiseHandlers=null;(isError?asyncPromiseHandlers.reject:asyncPromiseHandlers.resolve)(asyncWasmReturnValue);handled=true;}}if(isError&&!handled){throw asyncWasmReturnValue}});reachedAfterCallback=true;if(!reachedCallback){Asyncify.state=Asyncify.State.Unwinding;Asyncify.currData=Asyncify.allocateData();if(typeof Browser!="undefined"&&Browser.mainLoop.func){Browser.mainLoop.pause();}runAndAbortIfError(()=>_asyncify_start_unwind(Asyncify.currData));}}else if(Asyncify.state===Asyncify.State.Rewinding){Asyncify.state=Asyncify.State.Normal;runAndAbortIfError(_asyncify_stop_rewind);_free(Asyncify.currData);Asyncify.currData=null;Asyncify.sleepCallbacks.forEach(callUserCallback);}else {abort(`invalid state: ${Asyncify.state}`);}return Asyncify.handleSleepReturnValue},handleAsync(startAsync){return Asyncify.handleSleep(wakeUp=>{startAsync().then(wakeUp);})}};FS.createPreloadedFile=FS_createPreloadedFile;FS.staticInit();var wasmImports={TVMFFIWasmFunctionDeleter:_TVMFFIWasmFunctionDeleter,TVMFFIWasmSafeCall:_TVMFFIWasmSafeCall,clock_time_get:_clock_time_get,emscripten_notify_memory_growth:_emscripten_notify_memory_growth,environ_get:_environ_get,environ_sizes_get:_environ_sizes_get,fd_close:_fd_close,fd_read:_fd_read,fd_seek:_fd_seek,fd_write:_fd_write,proc_exit:_proc_exit};var wasmExports=createWasm();var _malloc=a0=>(_malloc=wasmExports["malloc"])(a0);Module["_TVMFFIBacktrace"]=(a0,a1,a2,a3)=>(Module["_TVMFFIBacktrace"]=wasmExports["TVMFFIBacktrace"])(a0,a1,a2,a3);Module["_TVMFFITypeGetOrAllocIndex"]=(a0,a1,a2,a3,a4,a5)=>(Module["_TVMFFITypeGetOrAllocIndex"]=wasmExports["TVMFFITypeGetOrAllocIndex"])(a0,a1,a2,a3,a4,a5);Module["_TVMFFIFunctionGetGlobal"]=(a0,a1)=>(Module["_TVMFFIFunctionGetGlobal"]=wasmExports["TVMFFIFunctionGetGlobal"])(a0,a1);Module["__ZN3tvm7runtime11MemoryScope3GetERKNS_3ffi6StringE"]=(a0,a1)=>(Module["__ZN3tvm7runtime11MemoryScope3GetERKNS_3ffi6StringE"]=wasmExports["_ZN3tvm7runtime11MemoryScope3GetERKNS_3ffi6StringE"])(a0,a1);Module["__ZN3tvm7runtime10StartTimerE8DLDevice"]=(a0,a1)=>(Module["__ZN3tvm7runtime10StartTimerE8DLDevice"]=wasmExports["_ZN3tvm7runtime10StartTimerE8DLDevice"])(a0,a1);Module["__ZN3tvm7runtime6detail14LogMessageImplERKNSt3__212basic_stringIcNS2_11char_traitsIcEENS2_9allocatorIcEEEEiiSA_"]=(a0,a1,a2,a3)=>(Module["__ZN3tvm7runtime6detail14LogMessageImplERKNSt3__212basic_stringIcNS2_11char_traitsIcEENS2_9allocatorIcEEEEiiSA_"]=wasmExports["_ZN3tvm7runtime6detail14LogMessageImplERKNSt3__212basic_stringIcNS2_11char_traitsIcEENS2_9allocatorIcEEEEiiSA_"])(a0,a1,a2,a3);Module["__ZN3tvm7runtime17WrapTimeEvaluatorENS_3ffi8FunctionE8DLDeviceiiiiiiiS2_"]=(a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10)=>(Module["__ZN3tvm7runtime17WrapTimeEvaluatorENS_3ffi8FunctionE8DLDeviceiiiiiiiS2_"]=wasmExports["_ZN3tvm7runtime17WrapTimeEvaluatorENS_3ffi8FunctionE8DLDeviceiiiiiiiS2_"])(a0,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10);Module["__ZN3tvm7runtime10LoadTensorEPNS_7support6StreamE"]=(a0,a1)=>(Module["__ZN3tvm7runtime10LoadTensorEPNS_7support6StreamE"]=wasmExports["_ZN3tvm7runtime10LoadTensorEPNS_7support6StreamE"])(a0,a1);Module["__ZN3tvm7runtime5EmptyENS_3ffi5ShapeE10DLDataType8DLDeviceNS1_8OptionalINS0_11MemoryScopeEvEE"]=(a0,a1,a2,a3,a4)=>(Module["__ZN3tvm7runtime5EmptyENS_3ffi5ShapeE10DLDataType8DLDeviceNS1_8OptionalINS0_11MemoryScopeEvEE"]=wasmExports["_ZN3tvm7runtime5EmptyENS_3ffi5ShapeE10DLDataType8DLDeviceNS1_8OptionalINS0_11MemoryScopeEvEE"])(a0,a1,a2,a3,a4);Module["__ZN3tvm7runtime10SaveTensorENS_3ffi10TensorViewEPNS_7support6StreamE"]=(a0,a1)=>(Module["__ZN3tvm7runtime10SaveTensorENS_3ffi10TensorViewEPNS_7support6StreamE"]=wasmExports["_ZN3tvm7runtime10SaveTensorENS_3ffi10TensorViewEPNS_7support6StreamE"])(a0,a1);Module["__ZN3tvm7runtime11CopyToBytesENS_3ffi10TensorViewEPvmS3_"]=(a0,a1,a2,a3)=>(Module["__ZN3tvm7runtime11CopyToBytesENS_3ffi10TensorViewEPvmS3_"]=wasmExports["_ZN3tvm7runtime11CopyToBytesENS_3ffi10TensorViewEPvmS3_"])(a0,a1,a2,a3);Module["_TVMFFIEnvSetStream"]=(a0,a1,a2,a3)=>(Module["_TVMFFIEnvSetStream"]=wasmExports["TVMFFIEnvSetStream"])(a0,a1,a2,a3);Module["_TVMFFIEnvGetStream"]=(a0,a1)=>(Module["_TVMFFIEnvGetStream"]=wasmExports["TVMFFIEnvGetStream"])(a0,a1);Module["_TVMBackendSetDevice"]=(a0,a1)=>(Module["_TVMBackendSetDevice"]=wasmExports["TVMBackendSetDevice"])(a0,a1);Module["_TVMBackendGetDeviceIndex"]=(a0,a1)=>(Module["_TVMBackendGetDeviceIndex"]=wasmExports["TVMBackendGetDeviceIndex"])(a0,a1);Module["_TVMBackendAllocWorkspace"]=(a0,a1,a2,a3,a4)=>(Module["_TVMBackendAllocWorkspace"]=wasmExports["TVMBackendAllocWorkspace"])(a0,a1,a2,a3,a4);Module["_TVMBackendFreeWorkspace"]=(a0,a1,a2)=>(Module["_TVMBackendFreeWorkspace"]=wasmExports["TVMBackendFreeWorkspace"])(a0,a1,a2);Module["__ZN3tvm7runtime13CopyFromBytesENS_3ffi10TensorViewEPKvmPv"]=(a0,a1,a2,a3)=>(Module["__ZN3tvm7runtime13CopyFromBytesENS_3ffi10TensorViewEPKvmPv"]=wasmExports["_ZN3tvm7runtime13CopyFromBytesENS_3ffi10TensorViewEPKvmPv"])(a0,a1,a2,a3);Module["__ZN3tvm7runtime22CreateTensorMemoryPoolE8DLDevice"]=(a0,a1)=>(Module["__ZN3tvm7runtime22CreateTensorMemoryPoolE8DLDevice"]=wasmExports["_ZN3tvm7runtime22CreateTensorMemoryPoolE8DLDevice"])(a0,a1);Module["__ZN3tvm7runtime10CreateViewENS_3ffi6TensorENS1_5ShapeE10DLDataTypey"]=(a0,a1,a2,a3,a4)=>(Module["__ZN3tvm7runtime10CreateViewENS_3ffi6TensorENS1_5ShapeE10DLDataTypey"]=wasmExports["_ZN3tvm7runtime10CreateViewENS_3ffi6TensorENS1_5ShapeE10DLDataTypey"])(a0,a1,a2,a3,a4);Module["_TVMFFIDataTypeToString"]=(a0,a1)=>(Module["_TVMFFIDataTypeToString"]=wasmExports["TVMFFIDataTypeToString"])(a0,a1);Module["__ZN3tvm7runtime6CopyToENS_3ffi10TensorViewE8DLDeviceNS1_8OptionalINS0_11MemoryScopeEvEE"]=(a0,a1,a2,a3)=>(Module["__ZN3tvm7runtime6CopyToENS_3ffi10TensorViewE8DLDeviceNS1_8OptionalINS0_11MemoryScopeEvEE"]=wasmExports["_ZN3tvm7runtime6CopyToENS_3ffi10TensorViewE8DLDeviceNS1_8OptionalINS0_11MemoryScopeEvEE"])(a0,a1,a2,a3);Module["__ZN3tvm7runtime10CopyFromToENS_3ffi10TensorViewES2_Pv"]=(a0,a1,a2)=>(Module["__ZN3tvm7runtime10CopyFromToENS_3ffi10TensorViewES2_Pv"]=wasmExports["_ZN3tvm7runtime10CopyFromToENS_3ffi10TensorViewES2_Pv"])(a0,a1,a2);Module["_TVMFFIGetCustomAllocator"]=()=>(Module["_TVMFFIGetCustomAllocator"]=wasmExports["TVMFFIGetCustomAllocator"])();Module["_TVMFFISetCustomAllocator"]=a0=>(Module["_TVMFFISetCustomAllocator"]=wasmExports["TVMFFISetCustomAllocator"])(a0);Module["_TVMFFIDataTypeFromString"]=(a0,a1)=>(Module["_TVMFFIDataTypeFromString"]=wasmExports["TVMFFIDataTypeFromString"])(a0,a1);Module["_TVMFFIErrorSetRaisedFromCStr"]=(a0,a1)=>(Module["_TVMFFIErrorSetRaisedFromCStr"]=wasmExports["TVMFFIErrorSetRaisedFromCStr"])(a0,a1);Module["_TVMFFIErrorSetRaisedFromCStrParts"]=(a0,a1,a2)=>(Module["_TVMFFIErrorSetRaisedFromCStrParts"]=wasmExports["TVMFFIErrorSetRaisedFromCStrParts"])(a0,a1,a2);Module["_TVMFFIErrorSetRaised"]=a0=>(Module["_TVMFFIErrorSetRaised"]=wasmExports["TVMFFIErrorSetRaised"])(a0);Module["_TVMFFIErrorMoveFromRaised"]=a0=>(Module["_TVMFFIErrorMoveFromRaised"]=wasmExports["TVMFFIErrorMoveFromRaised"])(a0);Module["_TVMFFIErrorCreate"]=(a0,a1,a2,a3)=>(Module["_TVMFFIErrorCreate"]=wasmExports["TVMFFIErrorCreate"])(a0,a1,a2,a3);Module["_TVMFFIErrorCreateWithCauseAndExtraContext"]=(a0,a1,a2,a3,a4,a5)=>(Module["_TVMFFIErrorCreateWithCauseAndExtraContext"]=wasmExports["TVMFFIErrorCreateWithCauseAndExtraContext"])(a0,a1,a2,a3,a4,a5);Module["_TVMFFIEnvCheckSignals"]=()=>(Module["_TVMFFIEnvCheckSignals"]=wasmExports["TVMFFIEnvCheckSignals"])();Module["_TVMFFIEnvRegisterCAPI"]=(a0,a1)=>(Module["_TVMFFIEnvRegisterCAPI"]=wasmExports["TVMFFIEnvRegisterCAPI"])(a0,a1);Module["_TVMFFIEnvSetDLPackManagedTensorAllocator"]=(a0,a1,a2)=>(Module["_TVMFFIEnvSetDLPackManagedTensorAllocator"]=wasmExports["TVMFFIEnvSetDLPackManagedTensorAllocator"])(a0,a1,a2);Module["_TVMFFIEnvGetDLPackManagedTensorAllocator"]=()=>(Module["_TVMFFIEnvGetDLPackManagedTensorAllocator"]=wasmExports["TVMFFIEnvGetDLPackManagedTensorAllocator"])();Module["_TVMFFIEnvTensorAlloc"]=(a0,a1)=>(Module["_TVMFFIEnvTensorAlloc"]=wasmExports["TVMFFIEnvTensorAlloc"])(a0,a1);Module["__ZN3tvm3ffi4json5ParseERKNS0_6StringEPS2_"]=(a0,a1,a2)=>(Module["__ZN3tvm3ffi4json5ParseERKNS0_6StringEPS2_"]=wasmExports["_ZN3tvm3ffi4json5ParseERKNS0_6StringEPS2_"])(a0,a1,a2);Module["__ZN3tvm3ffi4json9StringifyERKNS0_3AnyERKNS0_8OptionalIivEE"]=(a0,a1,a2)=>(Module["__ZN3tvm3ffi4json9StringifyERKNS0_3AnyERKNS0_8OptionalIivEE"]=wasmExports["_ZN3tvm3ffi4json9StringifyERKNS0_3AnyERKNS0_8OptionalIivEE"])(a0,a1,a2);Module["__ZN3tvm3ffi6Module19VisitContextSymbolsERKNS0_13TypedFunctionIFvNS0_6StringEPvEEE"]=a0=>(Module["__ZN3tvm3ffi6Module19VisitContextSymbolsERKNS0_13TypedFunctionIFvNS0_6StringEPvEEE"]=wasmExports["_ZN3tvm3ffi6Module19VisitContextSymbolsERKNS0_13TypedFunctionIFvNS0_6StringEPvEEE"])(a0);Module["_TVMFFIEnvModRegisterContextSymbol"]=(a0,a1)=>(Module["_TVMFFIEnvModRegisterContextSymbol"]=wasmExports["TVMFFIEnvModRegisterContextSymbol"])(a0,a1);Module["_TVMFFIEnvModRegisterSystemLibSymbol"]=(a0,a1)=>(Module["_TVMFFIEnvModRegisterSystemLibSymbol"]=wasmExports["TVMFFIEnvModRegisterSystemLibSymbol"])(a0,a1);Module["__ZN3tvm3ffi6Module12LoadFromFileERKNS0_6StringE"]=(a0,a1)=>(Module["__ZN3tvm3ffi6Module12LoadFromFileERKNS0_6StringE"]=wasmExports["_ZN3tvm3ffi6Module12LoadFromFileERKNS0_6StringE"])(a0,a1);Module["_TVMFFIEnvModLookupFromImports"]=(a0,a1,a2)=>(Module["_TVMFFIEnvModLookupFromImports"]=wasmExports["TVMFFIEnvModLookupFromImports"])(a0,a1,a2);Module["_TVMFFIFunctionCreate"]=(a0,a1,a2,a3)=>(Module["_TVMFFIFunctionCreate"]=wasmExports["TVMFFIFunctionCreate"])(a0,a1,a2,a3);Module["_TVMFFIAnyViewToOwnedAny"]=(a0,a1)=>(Module["_TVMFFIAnyViewToOwnedAny"]=wasmExports["TVMFFIAnyViewToOwnedAny"])(a0,a1);Module["_TVMFFIFunctionSetGlobal"]=(a0,a1,a2)=>(Module["_TVMFFIFunctionSetGlobal"]=wasmExports["TVMFFIFunctionSetGlobal"])(a0,a1,a2);Module["_TVMFFIFunctionSetGlobalFromMethodInfo"]=(a0,a1)=>(Module["_TVMFFIFunctionSetGlobalFromMethodInfo"]=wasmExports["TVMFFIFunctionSetGlobalFromMethodInfo"])(a0,a1);Module["_TVMFFIFunctionCall"]=(a0,a1,a2,a3)=>(Module["_TVMFFIFunctionCall"]=wasmExports["TVMFFIFunctionCall"])(a0,a1,a2,a3);Module["_TVMFFIHandleInitOnce"]=(a0,a1)=>(Module["_TVMFFIHandleInitOnce"]=wasmExports["TVMFFIHandleInitOnce"])(a0,a1);Module["_TVMFFIHandleDeinitOnce"]=(a0,a1)=>(Module["_TVMFFIHandleDeinitOnce"]=wasmExports["TVMFFIHandleDeinitOnce"])(a0,a1);Module["_TVMFFIGetVersion"]=a0=>(Module["_TVMFFIGetVersion"]=wasmExports["TVMFFIGetVersion"])(a0);Module["_TVMFFIObjectDecRef"]=a0=>(Module["_TVMFFIObjectDecRef"]=wasmExports["TVMFFIObjectDecRef"])(a0);Module["_TVMFFIObjectIncRef"]=a0=>(Module["_TVMFFIObjectIncRef"]=wasmExports["TVMFFIObjectIncRef"])(a0);Module["_TVMFFIObjectCreateOpaque"]=(a0,a1,a2,a3)=>(Module["_TVMFFIObjectCreateOpaque"]=wasmExports["TVMFFIObjectCreateOpaque"])(a0,a1,a2,a3);Module["_TVMFFITypeKeyToIndex"]=(a0,a1)=>(Module["_TVMFFITypeKeyToIndex"]=wasmExports["TVMFFITypeKeyToIndex"])(a0,a1);Module["_TVMFFITypeRegisterField"]=(a0,a1)=>(Module["_TVMFFITypeRegisterField"]=wasmExports["TVMFFITypeRegisterField"])(a0,a1);Module["_TVMFFITypeRegisterMethod"]=(a0,a1)=>(Module["_TVMFFITypeRegisterMethod"]=wasmExports["TVMFFITypeRegisterMethod"])(a0,a1);Module["_TVMFFITypeRegisterMetadata"]=(a0,a1)=>(Module["_TVMFFITypeRegisterMetadata"]=wasmExports["TVMFFITypeRegisterMetadata"])(a0,a1);Module["_TVMFFITypeRegisterAttr"]=(a0,a1,a2)=>(Module["_TVMFFITypeRegisterAttr"]=wasmExports["TVMFFITypeRegisterAttr"])(a0,a1,a2);Module["_TVMFFIGetTypeAttrColumn"]=a0=>(Module["_TVMFFIGetTypeAttrColumn"]=wasmExports["TVMFFIGetTypeAttrColumn"])(a0);Module["_TVMFFIGetTypeInfo"]=a0=>(Module["_TVMFFIGetTypeInfo"]=wasmExports["TVMFFIGetTypeInfo"])(a0);Module["_TVMFFIStringFromByteArray"]=(a0,a1)=>(Module["_TVMFFIStringFromByteArray"]=wasmExports["TVMFFIStringFromByteArray"])(a0,a1);Module["_TVMFFIBytesFromByteArray"]=(a0,a1)=>(Module["_TVMFFIBytesFromByteArray"]=wasmExports["TVMFFIBytesFromByteArray"])(a0,a1);Module["_TVMFFIBigIntFromByteArray"]=(a0,a1)=>(Module["_TVMFFIBigIntFromByteArray"]=wasmExports["TVMFFIBigIntFromByteArray"])(a0,a1);Module["_TVMFFIBigIntGetContentByteArray"]=(a0,a1)=>(Module["_TVMFFIBigIntGetContentByteArray"]=wasmExports["TVMFFIBigIntGetContentByteArray"])(a0,a1);Module["_TVMFFITensorCreateUnsafeView"]=(a0,a1,a2)=>(Module["_TVMFFITensorCreateUnsafeView"]=wasmExports["TVMFFITensorCreateUnsafeView"])(a0,a1,a2);Module["_TVMFFITensorFromDLPack"]=(a0,a1,a2,a3)=>(Module["_TVMFFITensorFromDLPack"]=wasmExports["TVMFFITensorFromDLPack"])(a0,a1,a2,a3);Module["_TVMFFITensorFromDLPackVersioned"]=(a0,a1,a2,a3)=>(Module["_TVMFFITensorFromDLPackVersioned"]=wasmExports["TVMFFITensorFromDLPackVersioned"])(a0,a1,a2,a3);Module["_TVMFFITensorToDLPack"]=(a0,a1)=>(Module["_TVMFFITensorToDLPack"]=wasmExports["TVMFFITensorToDLPack"])(a0,a1);Module["_TVMFFITensorToDLPackVersioned"]=(a0,a1)=>(Module["_TVMFFITensorToDLPackVersioned"]=wasmExports["TVMFFITensorToDLPackVersioned"])(a0,a1);Module["___tvm_ffi_testing_dll_schema_id_int"]=(a0,a1,a2,a3)=>(Module["___tvm_ffi_testing_dll_schema_id_int"]=wasmExports["__tvm_ffi_testing_dll_schema_id_int"])(a0,a1,a2,a3);Module["___tvm_ffi_testing_dll_test_add_with_docstring"]=(a0,a1,a2,a3)=>(Module["___tvm_ffi_testing_dll_test_add_with_docstring"]=wasmExports["__tvm_ffi_testing_dll_test_add_with_docstring"])(a0,a1,a2,a3);Module["_TVMFFITestingDummyTarget"]=()=>(Module["_TVMFFITestingDummyTarget"]=wasmExports["TVMFFITestingDummyTarget"])();Module["__ZN3tvm7runtime2vm19TensorCacheMetadata11LoadFromStrERKNSt3__212basic_stringIcNS3_11char_traitsIcEENS3_9allocatorIcEEEESB_"]=(a0,a1,a2)=>(Module["__ZN3tvm7runtime2vm19TensorCacheMetadata11LoadFromStrERKNSt3__212basic_stringIcNS3_11char_traitsIcEENS3_9allocatorIcEEEESB_"]=wasmExports["_ZN3tvm7runtime2vm19TensorCacheMetadata11LoadFromStrERKNSt3__212basic_stringIcNS3_11char_traitsIcEENS3_9allocatorIcEEEESB_"])(a0,a1,a2);Module["__ZN3tvm7runtime2vm19TensorCacheMetadata4LoadERKNSt3__212basic_stringIcNS3_11char_traitsIcEENS3_9allocatorIcEEEE"]=(a0,a1)=>(Module["__ZN3tvm7runtime2vm19TensorCacheMetadata4LoadERKNSt3__212basic_stringIcNS3_11char_traitsIcEENS3_9allocatorIcEEEE"]=wasmExports["_ZN3tvm7runtime2vm19TensorCacheMetadata4LoadERKNSt3__212basic_stringIcNS3_11char_traitsIcEENS3_9allocatorIcEEEE"])(a0,a1);Module["__ZNK3tvm7runtime2vm19TensorCacheMetadata10FileRecord11ParamRecord4LoadE8DLDevicePKNSt3__212basic_stringIcNS6_11char_traitsIcEENS6_9allocatorIcEEEEPNS_3ffi8OptionalINSF_6TensorEvEE"]=(a0,a1,a2,a3,a4)=>(Module["__ZNK3tvm7runtime2vm19TensorCacheMetadata10FileRecord11ParamRecord4LoadE8DLDevicePKNSt3__212basic_stringIcNS6_11char_traitsIcEENS6_9allocatorIcEEEEPNS_3ffi8OptionalINSF_6TensorEvEE"]=wasmExports["_ZNK3tvm7runtime2vm19TensorCacheMetadata10FileRecord11ParamRecord4LoadE8DLDevicePKNSt3__212basic_stringIcNS6_11char_traitsIcEENS6_9allocatorIcEEEEPNS_3ffi8OptionalINSF_6TensorEvEE"])(a0,a1,a2,a3,a4);Module["__ZNK3tvm7runtime2vm19TensorCacheMetadata10FileRecord4LoadE8DLDeviceRKNSt3__212basic_stringIcNS5_11char_traitsIcEENS5_9allocatorIcEEEEPSB_PNS_3ffi8OptionalINSF_6TensorEvEE"]=(a0,a1,a2,a3,a4,a5)=>(Module["__ZNK3tvm7runtime2vm19TensorCacheMetadata10FileRecord4LoadE8DLDeviceRKNSt3__212basic_stringIcNS5_11char_traitsIcEENS5_9allocatorIcEEEEPSB_PNS_3ffi8OptionalINSF_6TensorEvEE"]=wasmExports["_ZNK3tvm7runtime2vm19TensorCacheMetadata10FileRecord4LoadE8DLDeviceRKNSt3__212basic_stringIcNS5_11char_traitsIcEENS5_9allocatorIcEEEEPSB_PNS_3ffi8OptionalINSF_6TensorEvEE"])(a0,a1,a2,a3,a4,a5);Module["__ZN3tvm7runtime6detail27RegisterBuiltinMemoryScopesEv"]=()=>(Module["__ZN3tvm7runtime6detail27RegisterBuiltinMemoryScopesEv"]=wasmExports["_ZN3tvm7runtime6detail27RegisterBuiltinMemoryScopesEv"])();Module["__ZN3tvm7runtime11MemoryScope6GlobalEv"]=()=>(Module["__ZN3tvm7runtime11MemoryScope6GlobalEv"]=wasmExports["_ZN3tvm7runtime11MemoryScope6GlobalEv"])();Module["_TVMBackendParallelLaunch"]=(a0,a1,a2)=>(Module["_TVMBackendParallelLaunch"]=wasmExports["TVMBackendParallelLaunch"])(a0,a1,a2);Module["_TVMBackendParallelBarrier"]=(a0,a1)=>(Module["_TVMBackendParallelBarrier"]=wasmExports["TVMBackendParallelBarrier"])(a0,a1);Module["__ZN3tvm7runtime6detail12LogFatalImplERKNSt3__212basic_stringIcNS2_11char_traitsIcEENS2_9allocatorIcEEEEiSA_"]=(a0,a1,a2)=>(Module["__ZN3tvm7runtime6detail12LogFatalImplERKNSt3__212basic_stringIcNS2_11char_traitsIcEENS2_9allocatorIcEEEEiSA_"]=wasmExports["_ZN3tvm7runtime6detail12LogFatalImplERKNSt3__212basic_stringIcNS2_11char_traitsIcEENS2_9allocatorIcEEEEiSA_"])(a0,a1,a2);var _free=a0=>(_free=wasmExports["free"])(a0);Module["_TVMWasmAllocSpace"]=a0=>(Module["_TVMWasmAllocSpace"]=wasmExports["TVMWasmAllocSpace"])(a0);Module["_TVMWasmFreeSpace"]=a0=>(Module["_TVMWasmFreeSpace"]=wasmExports["TVMWasmFreeSpace"])(a0);Module["_TVMFFIWasmFunctionCreate"]=(a0,a1)=>(Module["_TVMFFIWasmFunctionCreate"]=wasmExports["TVMFFIWasmFunctionCreate"])(a0,a1);Module["_TVMFFIWasmGetLastError"]=()=>(Module["_TVMFFIWasmGetLastError"]=wasmExports["TVMFFIWasmGetLastError"])();var __initialize=Module["__initialize"]=()=>(__initialize=Module["__initialize"]=wasmExports["_initialize"])();var _asyncify_start_unwind=a0=>(_asyncify_start_unwind=wasmExports["asyncify_start_unwind"])(a0);var _asyncify_stop_unwind=()=>(_asyncify_stop_unwind=wasmExports["asyncify_stop_unwind"])();var _asyncify_start_rewind=a0=>(_asyncify_start_rewind=wasmExports["asyncify_start_rewind"])(a0);var _asyncify_stop_rewind=()=>(_asyncify_stop_rewind=wasmExports["asyncify_stop_rewind"])();var calledRun;dependenciesFulfilled=function runCaller(){if(!calledRun)run();if(!calledRun)dependenciesFulfilled=runCaller;};function callMain(args=[]){var entryFunction=__initialize;try{entryFunction();var ret=0;exitJS(ret,true);return ret}catch(e){return handleException(e)}}function run(args=arguments_){if(runDependencies>0){return}preRun();if(runDependencies>0){return}function doRun(){if(calledRun)return;calledRun=true;Module["calledRun"]=true;if(ABORT)return;initRuntime();preMain();if(Module["onRuntimeInitialized"])Module["onRuntimeInitialized"]();if(shouldRunNow)callMain(args);postRun();}if(Module["setStatus"]){Module["setStatus"]("Running...");setTimeout(function(){setTimeout(function(){Module["setStatus"]("");},1);doRun();},1);}else {doRun();}}if(Module["preInit"]){if(typeof Module["preInit"]=="function")Module["preInit"]=[Module["preInit"]];while(Module["preInit"].length>0){Module["preInit"].pop()();}}var shouldRunNow=true;if(Module["noInitialRun"])shouldRunNow=false;run();

        this.Module = Module;
        this.start = Module.wasmLibraryProvider.start;
        this.imports = Module.wasmLibraryProvider.imports;
        this.wasiImport = this.imports["wasi_snapshot_preview1"];
    }

    /**
     * Get performance measurement.
     */
    function getPerformance() {
        if (typeof performance === "undefined") {
            const performanceNode = require("perf_hooks");
            return performanceNode.performance;
        }
        else {
            return performance;
        }
    }
    /**
     * Create a new websocket for a given URL
     * @param url The url.
     */
    function createWebSocket(url) {
        if (typeof WebSocket === "undefined") {
            const WebSocket = require("ws");
            return new WebSocket(url);
        }
        else {
            return new WebSocket(url);
        }
    }
    /**
     * Create a WASI based on current environment.
     *
     * @return A wasi that can run on broswer or local.
     */
    function createPolyfillWASI() {
        return new EmccWASI();
    }

    /*
     * Licensed to the Apache Software Foundation (ASF) under one
     * or more contributor license agreements.  See the NOTICE file
     * distributed with this work for additional information
     * regarding copyright ownership.  The ASF licenses this file
     * to you under the Apache License, Version 2.0 (the
     * "License"); you may not use this file except in compliance
     * with the License.  You may obtain a copy of the License at
     *
     *   http://www.apache.org/licenses/LICENSE-2.0
     *
     * Unless required by applicable law or agreed to in writing,
     * software distributed under the License is distributed on an
     * "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY
     * KIND, either express or implied.  See the License for the
     * specific language governing permissions and limitations
     * under the License.
     */
    /**
     * @internal
     * FFI Library wrapper, maintains most runtime states.
     */
    class FFILibrary {
        constructor(wasmInstance, imports) {
            this.recycledCallStacks = [];
            this.wasmInstance = wasmInstance;
            this.memory = new Memory(this.detectWasmMemory(this.wasmInstance, imports));
            assert(this.wasmInstance.exports !== undefined, "Expect the library module contains exports");
            this.exports = this.wasmInstance.exports;
            this.wasm32 = this.memory.wasm32;
            this.validateInstance();
        }
        dispose() {
            var _a;
            while (this.recycledCallStacks.length != 0) {
                this.recycledCallStacks.pop().dispose();
            }
            (_a = this.webGPUContext) === null || _a === void 0 ? void 0 : _a.dispose();
        }
        sizeofPtr() {
            return this.memory.sizeofPtr();
        }
        checkCall(code) {
            if (code != 0) {
                const msgPtr = this.exports
                    .TVMFFIWasmGetLastError();
                throw new Error(this.memory.loadCString(msgPtr));
            }
        }
        getOrAllocCallStack() {
            if (this.recycledCallStacks.length != 0) {
                return this.recycledCallStacks.pop();
            }
            return new CachedCallStack(this.memory, this.exports.TVMWasmAllocSpace, this.exports.TVMWasmFreeSpace);
        }
        recycleCallStack(callstack) {
            callstack.reset();
            this.recycledCallStacks.push(callstack);
        }
        validateInstance() {
            this.checkExports(["TVMWasmAllocSpace", "TVMWasmFreeSpace"]);
        }
        checkExports(funcNames) {
            const missList = [];
            for (const name of funcNames) {
                const f = this.exports[name];
                if (!(f instanceof Function)) {
                    missList.push(name);
                }
            }
            if (missList.length != 0) {
                throw new Error("Cannot find " + missList + " in exports");
            }
        }
        detectWasmMemory(instance, imports) {
            if (instance.exports.memory instanceof WebAssembly.Memory) {
                return instance.exports.memory;
            }
            if (imports.env && imports.env.memory instanceof WebAssembly.Memory) {
                return imports.env.memory;
            }
            throw new Error("Cannt detect wasm memory from imports " +
                imports +
                " or exports" +
                instance.exports);
        }
    }
    /**
     * @internal
     * Manages extra runtime context for the runtime.
     */
    class RuntimeContext {
        constructor(getGlobalFunc) {
            this.autoDisposeScope = [];
            this.functionListGlobalNamesFunctor = getGlobalFunc("ffi.FunctionListGlobalNamesFunctor");
            this.moduleGetFunction = getGlobalFunc("ffi.ModuleGetFunction");
            this.moduleImport = getGlobalFunc("ffi.ModuleImportModule");
            this.tensorEmpty = getGlobalFunc("runtime.TensorAllocWithScope");
            this.tensorCopyFromTo = getGlobalFunc("runtime.TensorCopyFromTo");
            this.tensorCopyFromJSBytes = getGlobalFunc("tvmjs.runtime.TensorCopyFromBytes");
            this.tensorCopyToJSBytes = getGlobalFunc("tvmjs.runtime.TensorCopyToBytes");
            this.arrayGetItem = getGlobalFunc("ffi.ArrayGetItem");
            this.arrayGetSize = getGlobalFunc("ffi.ArraySize");
            this.arrayMake = getGlobalFunc("ffi.Array");
            this.arrayConcat = getGlobalFunc("tvmjs.runtime.ArrayConcat");
            this.getSysLib = getGlobalFunc("ffi.SystemLib");
            this.tensorCacheGet = getGlobalFunc("vm.builtin.tensor_cache.get");
            this.tensorCacheRemove = getGlobalFunc("vm.builtin.tensor_cache.remove");
            this.tensorCacheUpdate = getGlobalFunc("vm.builtin.tensor_cache.update");
            this.tensorCacheClear = getGlobalFunc("vm.builtin.tensor_cache.clear");
            this.arrayDecodeStorage = getGlobalFunc("tvmjs.array.decode_storage");
            this.arrayDecodeBF16ToF32Inplace = undefined;
            this.paramModuleFromCache = getGlobalFunc("vm.builtin.param_module_from_cache");
            this.paramModuleFromCacheByName = getGlobalFunc("vm.builtin.param_module_from_cache_by_name");
            this.makeShapeTuple = getGlobalFunc("ffi.Shape");
            this.tensorCreateView = getGlobalFunc("runtime.TensorCreateView");
            this.sampleTopPFromLogits = getGlobalFunc("vm.builtin.sample_top_p_from_logits");
            this.sampleTopPFromProb = getGlobalFunc("vm.builtin.sample_top_p_from_prob");
            this.applyRepetitionPenalty = getGlobalFunc("vm.builtin.apply_repetition_penalty");
            this.applyPresenceAndFrequencyPenalty = getGlobalFunc("vm.builtin.apply_presence_and_frequency_penalty");
            this.applySoftmaxWithTemperature = getGlobalFunc("vm.builtin.apply_softmax_with_temperature");
            this.concatEmbeddings = getGlobalFunc("tvmjs.runtime.ConcatEmbeddings");
        }
        dispose() {
            var _a, _b;
            // call array cache clear to clear all cached items
            this.tensorCacheClear.dispose();
            this.arrayGetItem.dispose();
            this.arrayGetSize.dispose();
            this.arrayMake.dispose();
            this.arrayConcat.dispose();
            this.tensorCacheGet.dispose();
            this.tensorCacheRemove.dispose();
            this.tensorCacheUpdate.dispose();
            this.arrayDecodeStorage.dispose();
            (_a = this.arrayDecodeBF16ToF32Inplace) === null || _a === void 0 ? void 0 : _a.dispose();
            this.paramModuleFromCache.dispose();
            this.paramModuleFromCacheByName.dispose();
            this.makeShapeTuple.dispose();
            this.tensorCreateView.dispose();
            this.sampleTopPFromLogits.dispose();
            this.applyRepetitionPenalty.dispose();
            this.applyPresenceAndFrequencyPenalty.dispose();
            this.applySoftmaxWithTemperature.dispose();
            (_b = this.concatEmbeddings) === null || _b === void 0 ? void 0 : _b.dispose();
        }
        beginScope() {
            this.autoDisposeScope.push([]);
        }
        endScope() {
            if (this.autoDisposeScope.length === 0) {
                throw Error("tvm.endScope called when the stack is empty.");
            }
            // automatically dispose all the tracked values in the current scope.
            const currScope = this.autoDisposeScope.pop();
            for (let i = 0; i < currScope.length; ++i) {
                const val = currScope[i];
                if (val !== undefined) {
                    val.dispose();
                }
            }
        }
        /**
         * Track object for dispose in current scope.
         *
         * @param obj The object to be tracked.
         * @returns the same object.
          * Note: This function only needs to be called for raw system C API values.
         *       The return value of PackedFunc will be automatically tracked.
         */
        attachToCurrentScope(obj) {
            if (this.autoDisposeScope.length === 0) {
                throw Error("Must call beginScope to use functions that returns TVM objects");
            }
            const currScope = this.autoDisposeScope[this.autoDisposeScope.length - 1];
            currScope.push(obj);
            return obj;
        }
        moveToParentScope(obj) {
            this.detachFromCurrentScope(obj);
            if (this.autoDisposeScope.length < 2) {
                throw Error("moveToParentScope: Parent scope do not exist");
            }
            const parentScope = this.autoDisposeScope[this.autoDisposeScope.length - 2];
            parentScope.push(obj);
            return obj;
        }
        detachFromCurrentScope(obj) {
            const currScope = this.autoDisposeScope[this.autoDisposeScope.length - 1];
            let occurrence = 0;
            for (let i = 0; i < currScope.length; ++i) {
                if (currScope[i] === obj) {
                    occurrence += 1;
                    currScope[i] = undefined;
                }
            }
            if (occurrence === 0) {
                throw Error("Cannot find obj in the current auto conversion pool");
            }
            if (occurrence > 1) {
                throw Error("Value attached to scope multiple times");
            }
            return obj;
        }
    }
    /**
     * A typed scalar constant used to represent a typed number
     * argument to PackedFunc calls.
     */
    class Scalar {
        constructor(value, dtype) {
            this.value = value;
            this.dtype = dtype;
        }
    }
    const DeviceEnumToStr = {
        1: "cpu",
        2: "cuda",
        4: "opencl",
        8: "metal",
        15: "webgpu"
    };
    const DeviceStrToEnum = {
        cpu: 1,
        cuda: 2,
        cl: 4,
        opencl: 4,
        vulkan: 7,
        metal: 8,
        webgpu: 15
    };
    /**
     * Represent a runtime context where a Tensor can reside.
     */
    class DLDevice {
        constructor(deviceType, deviceId, lib) {
            const tp = typeof deviceType;
            if (tp === "string") {
                this.deviceType = DeviceStrToEnum[deviceType];
                if (this.deviceType === undefined) {
                    throw new Error("Cannot recogonize deviceType " + deviceType);
                }
            }
            else if (tp === "number") {
                this.deviceType = deviceType;
            }
            else {
                throw new Error("Cannot take type " + tp + " as deviceType");
            }
            this.deviceId = deviceId;
            this.lib = lib;
        }
        /**
         * Synchronize the device
         */
        sync() {
            return __awaiter(this, void 0, void 0, function* () {
                if (this.deviceType === DeviceStrToEnum.webgpu) {
                    assert(this.lib.webGPUContext !== undefined);
                    yield this.lib.webGPUContext.sync();
                }
            });
        }
        toString() {
            return (DeviceEnumToStr[this.deviceType] + ":" + this.deviceId.toString());
        }
    }
    /**
     * The data type code in DLDataType
     */
    var DLDataTypeCode;
    (function (DLDataTypeCode) {
        DLDataTypeCode[DLDataTypeCode["Int"] = 0] = "Int";
        DLDataTypeCode[DLDataTypeCode["UInt"] = 1] = "UInt";
        DLDataTypeCode[DLDataTypeCode["Float"] = 2] = "Float";
        DLDataTypeCode[DLDataTypeCode["OpaqueHandle"] = 3] = "OpaqueHandle";
    })(DLDataTypeCode || (DLDataTypeCode = {}));
    const DLDataTypeCodeToStr = {
        0: "int",
        1: "uint",
        2: "float",
        3: "handle",
    };
    /**
     * Runtime data type of Tensor.
     */
    class DLDataType {
        constructor(code, bits, lanes) {
            this.code = code;
            this.bits = bits;
            this.lanes = lanes;
        }
        toString() {
            const ret = DLDataTypeCodeToStr[this.code] + this.bits.toString();
            if (this.lanes != 1) {
                return ret + "x" + this.lanes.toString();
            }
            else {
                return ret;
            }
        }
        numStorageBytes() {
            return (this.bits * this.lanes + 7) >> 3;
        }
    }
    /**
     * Generic object base
     */
    class TVMObject {
        constructor(handle, lib, ctx) {
            this.handle = handle;
            this.lib = lib;
            this.ctx = ctx;
        }
        dispose() {
            if (this.handle != 0) {
                this.lib.checkCall(this.lib.exports.TVMFFIObjectDecRef(this.handle));
                this.handle = 0;
            }
        }
        /**
         * Get handle of module, check it is not null.
         *
         * @param requireNotNull require handle is not null.
         * @returns The handle.
         */
        getHandle(requireNotNull = true) {
            if (requireNotNull && this.handle === 0) {
                throw Error("Object has already been disposed");
            }
            return this.handle;
        }
        /** get the type index of the object */
        typeIndex() {
            if (this.handle === 0) {
                throw Error("The current Object has already been disposed");
            }
            return this.lib.memory.loadObjectTypeIndex(this.handle);
        }
        /** get the type key of the object */
        typeKey() {
            const type_index = this.typeIndex();
            const typeInfoPtr = this.lib.exports.TVMFFIGetTypeInfo(type_index);
            return this.lib.memory.loadTypeInfoTypeKey(typeInfoPtr);
        }
    }
    /**
     * Cell holds the PackedFunc object.
     */
    class PackedFuncCell extends TVMObject {
        constructor(handle, lib, ctx) {
            super(handle, lib, ctx);
        }
    }
    /**
     * Tensor( n-dimnesional array).
     */
    class Tensor extends TVMObject {
        constructor(handle, lib, ctx, isView) {
            // if the array is a view, we need to create a new object with a null handle
            // so dispose won't trigger memory free
            const objectHandle = isView ? 0 : handle;
            super(objectHandle, lib, ctx);
            this.isView = isView;
            if (this.isView) {
                this.dltensor = handle;
            }
            else {
                this.dltensor = this.getDLTensorFromArrayHandle(this.handle);
            }
            // constant offsets.
            const arrayOffsetData = 0;
            const arrayOffsetContext = arrayOffsetData + this.lib.sizeofPtr();
            const arrayOffsetDevType = arrayOffsetContext;
            const arrayOffsetDevId = arrayOffsetContext + 4 /* SizeOf.I32 */;
            const arrayOffsetNdim = arrayOffsetContext + 8 /* SizeOf.DLDevice */;
            const arrayOffsetDtype = arrayOffsetNdim + 4 /* SizeOf.I32 */;
            const arrayOffsetDtypeCode = arrayOffsetDtype;
            const arrayOffsetDtypeBits = arrayOffsetDtype + 1 /* SizeOf.U8 */;
            const arrayOffsetDtypeLanes = arrayOffsetDtypeBits + 1 /* SizeOf.U8 */;
            const arrayOffsetShape = arrayOffsetDtype + 4 /* SizeOf.DLDataType */;
            const arrayOffsetStrides = arrayOffsetShape + this.lib.sizeofPtr();
            const byteOffsetUnaligned = arrayOffsetStrides + this.lib.sizeofPtr();
            const arrayOffsetByteOffset = Math.ceil(byteOffsetUnaligned / 8 /* SizeOf.I64 */) * 8 /* SizeOf.I64 */;
            // dataPtr
            this.dataPtr = lib.memory.loadPointer(this.dltensor);
            // ndim
            this.ndim = lib.memory.loadI32(this.dltensor + arrayOffsetNdim);
            // shape
            const cshapePtr = lib.memory.loadPointer(this.dltensor + arrayOffsetShape);
            this.shape = [];
            for (let i = 0; i < this.ndim; ++i) {
                this.shape.push(lib.memory.loadI64(cshapePtr + i * 8 /* SizeOf.I64 */));
            }
            // dtype
            const code = lib.memory.loadU8(this.dltensor + arrayOffsetDtypeCode);
            const bits = lib.memory.loadU8(this.dltensor + arrayOffsetDtypeBits);
            const lanes = lib.memory.loadU16(this.dltensor + arrayOffsetDtypeLanes);
            this.dlDataType = new DLDataType(code, bits, lanes);
            this.dtype = this.dlDataType.toString();
            // device
            const deviceType = lib.memory.loadI32(this.dltensor + arrayOffsetDevType);
            const deviceId = lib.memory.loadI32(this.dltensor + arrayOffsetDevId);
            this.device = new DLDevice(deviceType, deviceId, lib);
            // byte_offset
            this.byteOffset = lib.memory.loadU64(this.dltensor + arrayOffsetByteOffset);
        }
        /**
         * Create a view of the array.
         * @param shape The shape of the view.
         * @param dtype The data type of the new array.
         * @returns The new sliced ndarray.
         */
        view(shape, dtype) {
            const shapeArray = shape.map((value) => new Scalar(value, "int"));
            if (dtype === undefined) {
                dtype = this.dtype;
            }
            return this.ctx.tensorCreateView(this, this.ctx.makeShapeTuple(...shapeArray), this.dtype, 
            /*relative_byte_offset=*/ new Scalar(0, "int"));
        }
        /**
         * Get dataPtr of NDarray
         *
         * @returns The handle.
         */
        getDataPtr() {
            if (this.handle === 0) {
                throw Error("Tensor has already been disposed");
            }
            return this.dataPtr;
        }
        /**
         * Return the effective address of a CPU Tensor's storage.
         * @returns The address in Wasm linear memory.
         * @internal
         */
        getCPUDataAddress() {
            if (this.device.deviceType !== DeviceStrToEnum.cpu) {
                throw new Error("Can only obtain a linear-memory address for a CPU Tensor");
            }
            const address = this.getDataPtr() + this.byteOffset;
            if (!Number.isSafeInteger(address) || address < 0) {
                throw new Error("Invalid CPU Tensor storage address");
            }
            return address;
        }
        /**
         * Copy data from another Tensor or javascript array.
         * The number of elements must match.
         *
         * @param data The source data array.
         * @returns this
         */
        copyFrom(data) {
            if (data instanceof Tensor) {
                this.ctx.tensorCopyFromTo(data, this);
                return this;
            }
            else {
                const size = this.shape.reduce((a, b) => {
                    return a * b;
                }, 1);
                if (data.length != size) {
                    throw new Error("data size and shape mismatch data.length" +
                        data.length +
                        " vs " +
                        size);
                }
                let buffer;
                if (this.dtype === "float32") {
                    buffer = Float32Array.from(data).buffer;
                }
                else if (this.dtype === "float64") {
                    buffer = Float64Array.from(data).buffer;
                }
                else if (this.dtype === "int32") {
                    buffer = Int32Array.from(data).buffer;
                }
                else if (this.dtype === "int8") {
                    buffer = Int8Array.from(data).buffer;
                }
                else if (this.dtype === "uint8") {
                    buffer = Uint8Array.from(data).buffer;
                }
                else if (this.dtype === "uint32") {
                    buffer = Uint32Array.from(data).buffer;
                }
                else {
                    throw new Error("Unsupported data type " + this.dtype);
                }
                return this.copyFromRawBytes(new Uint8Array(buffer));
            }
        }
        /**
         * Copy data from raw bytes.
         * @param data Uint8Array of bytes.
         * @returns this
         */
        copyFromRawBytes(data) {
            const nbytes = this.numStorageBytes();
            if (nbytes != data.length) {
                throw new Error("Expect the data's length equals nbytes=" + nbytes);
            }
            // short cut for gpu copy
            if (this.device.deviceType === DeviceStrToEnum.webgpu) {
                if (this.byteOffset % 4 != 0 || data.length % 4 != 0) {
                    throw new Error("WebGPU raw byte copies require four-byte-aligned offsets and sizes");
                }
                const webGPUContext = this.lib.webGPUContext;
                if (webGPUContext === undefined) {
                    throw new Error("WebGPU context is not initialized");
                }
                webGPUContext.copyRawBytesToBuffer(data, this.getDataPtr(), this.byteOffset, data.length);
                return this;
            }
            // CPU copy
            this.ctx.tensorCopyFromJSBytes(this, data);
            return this;
        }
        numStorageBytes() {
            let totalBits = this.dlDataType.bits * this.dlDataType.lanes;
            if (!Number.isSafeInteger(totalBits) || totalBits < 0) {
                throw new Error(`Invalid tensor dtype bit width: ${totalBits}`);
            }
            for (const dim of this.shape) {
                if (!Number.isSafeInteger(dim) || dim < 0) {
                    throw new Error(`Invalid tensor dimension: ${dim}`);
                }
                totalBits *= dim;
                if (!Number.isSafeInteger(totalBits)) {
                    throw new Error("Tensor storage size exceeds JavaScript's safe integer range");
                }
            }
            return Math.ceil(totalBits / 8);
        }
        /**
         * Return a copied Uint8Array of the raw bytes in the Tensor.
         * @returns The result array.
         */
        toRawBytes() {
            if (this.device.deviceType != DeviceStrToEnum.cpu) {
                throw new Error("Can only sync copy CPU array, use cpu_arr.copyfrom(gpu_arr) then sync instead.");
            }
            return this.ctx.tensorCopyToJSBytes(this);
        }
        /**
         * Return a TypedArray copy of the Tensor, the specific type depends on
         * the dtype of the Tensor.
         * @returns The result array.
         */
        toArray() {
            const stype = this.dtype;
            if (stype === "float32") {
                return new Float32Array(this.toRawBytes().buffer);
            }
            else if (stype === "float64") {
                return new Float64Array(this.toRawBytes().buffer);
            }
            else if (stype === "int32") {
                return new Int32Array(this.toRawBytes().buffer);
            }
            else if (stype === "int8") {
                return new Int8Array(this.toRawBytes().buffer);
            }
            else if (stype === "uint8") {
                return new Uint8Array(this.toRawBytes().buffer);
            }
            else {
                throw new Error("Unsupported data type " + this.dtype);
            }
        }
        getDLTensorFromArrayHandle(handle) {
            return handle + 24 /* SizeOf.ObjectHeader */;
        }
    }
    /**
     * Runtime Module.
     */
    class Module extends TVMObject {
        constructor(handle, lib, ctx) {
            super(handle, lib, ctx);
        }
        /**
         * Get a function in the module.
         * @param name The name of the function.
         * @param queryImports Whether to also query imports
         * @returns The result function.
         */
        getFunction(name, queryImports = true) {
            return this.ctx.moduleGetFunction(this, name, queryImports);
        }
        /**
         * Import another module into the current runtime module.
         * @param mod The module to be imported.
         */
        importModule(mod) {
            this.ctx.moduleImport(this, mod);
        }
    }
    /** Runtime array object. */
    class TVMArray extends TVMObject {
        constructor(handle, lib, ctx) {
            super(handle, lib, ctx);
        }
        /**
         * @returns the size of the array.
         */
        size() {
            return this.ctx.arrayGetSize(this);
        }
        /**
         * Get index-th element of the array
         * @param index the array index.
         * @returns The element.
         */
        get(index) {
            return this.ctx.arrayGetItem(this, new Scalar(index, "int32"));
        }
    }
    /**
     *  VirtualMachine Executor.
     *
     *  This is a thin wrapper of the underlying TVM module.
     *  you can also directly call set_input, run, and get_output
     *  of underlying module functions
     */
    class VirtualMachine {
        /**
         * Constructor
         * @param mod The underlying module, need to be detached.
         * @param device The main device ro run VM on.
         */
        constructor(mod, device) {
            this.mod = mod;
            this.mod.getFunction("vm_initialization")(new Scalar(device.deviceType, "int"), new Scalar(device.deviceId, "int"), 
            // explicitly specify host device type
            new Scalar(DeviceStrToEnum.cpu, "int"), new Scalar(0, "int"));
        }
        dispose() {
            this.mod.dispose();
        }
        /**
         * Get a function in the VM module.
         * @param name The name of the function.
         * @returns The result function.
         */
        getFunction(name) {
            return this.mod.getFunction(name);
        }
        /**
         * Get the internal module.
         */
        getInternalModule() {
            return this.mod;
        }
    }
    /** Code used as the first argument of the async callback. */
    var AsyncCallbackCode;
    (function (AsyncCallbackCode) {
        AsyncCallbackCode[AsyncCallbackCode["kReturn"] = 4] = "kReturn";
        AsyncCallbackCode[AsyncCallbackCode["kException"] = 5] = "kException";
    })(AsyncCallbackCode || (AsyncCallbackCode = {}));
    /**
     * TVM runtime instance.
     *
     * All objects(Tensor, Module, PackedFunc) returned by TVM runtim function call
     * and PackedFunc instance are tracked through a scope mechanism that will get
     * auto-released when we call EndScope.
     *
     * This is necessarily to be able to release the underlying WASM and WebGPU memory that
     * are not tracked through JS native garbage collection mechanism.
     *
     * This does mean that we have to get familar with the following functions:
     * - {@link beginScope}
     * - {@link endScope}
     * - {@link withNewScope}
     * - {@link attachToCurrentScope}
     * - {@link detachFromCurrentScope}
     */
    class Instance {
        /**
         * Constructor
         *
         * importObject can also be a {@link LibraryProvider} object,
         * a WASI object, or an object containing wasmLibraryProvider field.
         *
         * @param wasmModule The input module or instance.
         * @param importObject The imports to initialize the wasmInstance if it is not provided.
         * @param wasmInstance Additional wasm instance argument for deferred construction.
         * @param env Directly specified environment module.
         *
         * @see Please use the async version {@link instantiate} when targeting browsers.
         */
        constructor(wasmModule, importObject = {}, wasmInstance, env) {
            this.cacheMetadata = {};
            this.asyncifyCallInProgress = false;
            this.initProgressCallback = [];
            this.deviceLostIsError = true; // whether device.lost is due to actual error or dispose()
            this.autoDisposeOnDeviceLost = true;
            this.cacheState = new CacheState();
            if (wasmInstance instanceof WebAssembly.Instance) {
                assert(env instanceof Environment, "env must be provided when passing in instance");
            }
            else {
                assert(env === undefined);
                env = new Environment(importObject);
                wasmInstance = new WebAssembly.Instance(wasmModule, env.imports);
            }
            env.start(wasmInstance);
            this.env = env;
            this.lib = new FFILibrary(wasmInstance, env.imports);
            this.memory = this.lib.memory;
            this.exports = this.lib.exports;
            this.asyncifyHandler = new AsyncifyHandler(this.exports, this.memory.memory);
            this.objFactory = new Map();
            this.ctx = new RuntimeContext((name) => {
                const autoAttachToScope = false;
                // runtime context function do not auto-release.
                return this.getGlobalFuncInternal(name, autoAttachToScope);
            });
            this.ctx.arrayDecodeBF16ToF32Inplace = this.getGlobalFuncInternalOptional("tvmjs.array.decode_bf16_to_f32_inplace", 
            /*autoAttachToScope=*/ false);
            this.registerEnvGlobalPackedFuncs();
            this.registerObjectFactoryFuncs();
            this.rng = new LinearCongruentialGenerator();
        }
        /**
         * Benchmark stable execution of the run function.
         *
          * @param run The run function.
          * @param dev The device to sync during each run.
          * @param number The number of times to compute the average.
          * @param repeat The number of times to repeat the run.
         */
        benchmark(run_1, dev_1) {
            return __awaiter(this, arguments, void 0, function* (run, dev, number = 10, repeat = 1) {
                // Skip first run as it can involve GPU warmup and module loading time.
                const perf = getPerformance();
                const results = [];
                // run with new scope
                this.withNewScope(run);
                yield dev.sync();
                for (let k = 0; k < repeat; ++k) {
                    const tstart = perf.now();
                    for (let i = 0; i < number; ++i) {
                        this.withNewScope(run);
                    }
                    yield dev.sync();
                    const tend = perf.now();
                    results.push((tend - tstart) / number);
                }
                return results;
            });
        }
        /**
         * Check whether we enabled asyncify mode
         * @returns The asynctify mode toggle
         */
        asyncifyEnabled() {
            return this.asyncifyHandler.enabled();
        }
        dispose() {
            this.deviceLostIsError = false; // prevent dispose to trigger device.lost error
            // order matters
            // dispose caches before ctx
            this.cacheState.dispose();
            // ctx release goes back into lib.
            this.ctx.dispose();
            this.lib.dispose();
            // Cannot set deviceLostIsError back to true here because GPUDevice.destroy() is asynchronous.
        }
        /**
         * Obtain the runtime information in readable format.
         */
        runtimeStatsText() {
            if (this.lib.webGPUContext !== undefined) {
                return this.lib.webGPUContext.runtimeStatsText();
            }
            else {
                return "";
            }
        }
        /**
         * Begin a new scope for tracking object disposal.
         */
        beginScope() {
            this.ctx.beginScope();
        }
        /**
         * End a scope and release all created TVM objects
         * under the current scope.
         *
         * Exception: one can call {@link moveToParentScope} to move
         * a value to parent scope.
         */
        endScope() {
            this.ctx.endScope();
        }
        /**
         * Perform action under a new scope.
         *
         * @param action The action function.
         * @returns The result value.
         *
          * Note: For action to return a valid value,
         *       we will need to call {@link moveToParentScope}
         *       for the objects that are created in the scope.
         */
        withNewScope(action) {
            this.beginScope();
            try {
                return action();
            }
            finally {
                this.endScope();
            }
        }
        /**
         * Attach a detached obj to the auto-release pool of the current scope.
         *
         * @param obj The input obj.
          * Note: Normally user do not need to call this function explicitly, as
         *       all library call return values are explicitly attached to
         *       the current scope. You only need to do so when you call
         *       {@link detachFromCurrentScope} to create a detached object.
         */
        attachToCurrentScope(obj) {
            return this.ctx.attachToCurrentScope(obj);
        }
        /**
         * Move obj's attachment to the parent scope.
         *
         * This function is useful to make sure objects are still
         * alive when exit the current scope.
         *
         * @param obj The object to be moved.
         * @returns The input obj.
         */
        moveToParentScope(obj) {
            return this.ctx.moveToParentScope(obj);
        }
        /**
         * Detach the object from the current scope
         * so it won't be released via auto-release during endscope.
         *
         * User needs to either explicitly call obj.dispose(), or
         * {@link attachToCurrentScope} to re-attach to the current scope.
         *
         * This function can be used to return values to the parent scope.
         * @param obj The object.
         */
        detachFromCurrentScope(obj) {
            return this.ctx.detachFromCurrentScope(obj);
        }
        /**
         * Get system-wide library module in the wasm.
         * System lib is a global module that contains self register functions in startup.
         * @returns The system library module.
         */
        systemLib() {
            return this.ctx.getSysLib();
        }
        /**
         * List all the global function names registered in the runtime.
         * @returns The name list.
         */
        listGlobalFuncNames() {
            return this.withNewScope(() => {
                const functor = this.ctx.functionListGlobalNamesFunctor();
                const numNames = functor(new Scalar(-1, "int"));
                const names = new Array(numNames);
                for (let i = 0; i < numNames; i++) {
                    names[i] = functor(new Scalar(i, "int"));
                }
                return names;
            });
        }
        /**
         * Register function to be global function in tvm runtime.
         * @param name The name of the function.
          * @param func Function to be registered.
         * @param override Whether overwrite function in existing registry.
         */
        registerFunc(name, func, override = false) {
            this.withNewScope(() => {
                const autoAttachToScope = true;
                // packed func can be released once it is registered
                const packedFunc = this.toPackedFuncInternal(func, autoAttachToScope);
                const ioverride = override ? 1 : 0;
                const stack = this.lib.getOrAllocCallStack();
                try {
                    const nameOffset = stack.allocByteArrayForString(name);
                    stack.commitToWasmMemory();
                    this.lib.checkCall(this.lib.exports.TVMFFIFunctionSetGlobal(stack.ptrFromOffset(nameOffset), packedFunc._tvmPackedCell.getHandle(), ioverride));
                }
                finally {
                    this.lib.recycleCallStack(stack);
                }
            });
        }
        /**
         * Get global PackedFunc from the runtime.
         * @param name The name of the function.
         * @returns The result function.
         */
        getGlobalFunc(name) {
            return this.getGlobalFuncInternal(name, true);
        }
        getGlobalFuncInternal(name, autoAttachToScope = true) {
            const ret = this.getGlobalFuncInternalOptional(name, autoAttachToScope);
            if (ret === undefined) {
                throw Error("Cannot find global function " + name);
            }
            return ret;
        }
        getGlobalFuncInternalOptional(name, autoAttachToScope = true) {
            const stack = this.lib.getOrAllocCallStack();
            let handle;
            try {
                const nameOffset = stack.allocByteArrayForString(name);
                const outOffset = stack.allocPtrArray(1);
                const outPtr = stack.ptrFromOffset(outOffset);
                stack.commitToWasmMemory(outOffset);
                this.lib.checkCall(this.exports.TVMFFIFunctionGetGlobal(stack.ptrFromOffset(nameOffset), outPtr));
                handle = this.memory.loadPointer(outPtr);
            }
            finally {
                this.lib.recycleCallStack(stack);
            }
            if (handle === 0) {
                return undefined;
            }
            const ret = this.makePackedFunc(handle);
            if (autoAttachToScope)
                this.ctx.attachToCurrentScope(ret);
            return ret;
        }
        /**
         * Check if func is PackedFunc.
         *
         * @param func The input.
         * @returns The check result.
         */
        isPackedFunc(func) {
            return typeof func === "function" && func.hasOwnProperty("_tvmPackedCell");
        }
        /**
         * Convert func to PackedFunc
         *
         * @param func Input function.
         * @returns The converted function.
         */
        toPackedFunc(func) {
            return this.toPackedFuncInternal(func, true);
        }
        toPackedFuncInternal(func, autoAttachToScope) {
            if (this.isPackedFunc(func))
                return func;
            const ret = this.createPackedFuncFromSafeCallType(this.wrapJSFuncAsSafeCallType(func));
            if (autoAttachToScope)
                return this.ctx.attachToCurrentScope(ret);
            return ret;
        }
        /**
        * Setup a virtual machine module with given device.
        *
        * @param dev DLDevice the device.
        * @returns The created virtual machime.
        */
        createVirtualMachine(dev) {
            const mod = this.ctx.detachFromCurrentScope(this.systemLib().getFunction("vm_load_executable")());
            return this.ctx.attachToCurrentScope(new VirtualMachine(mod, dev));
        }
        //-----------------------------------------------
        // Native Tensor Cache Support
        //-----------------------------------------------
        /**
         * Register a call back for fetch progress.
        *
         * @param cb the fetch progress callback.
         */
        registerInitProgressCallback(cb) {
            this.initProgressCallback.push(cb);
        }
        /**
         * Get parameters in the form of prefix_i
         *
         * @param prefix The parameter prefix.
         * @param numParams  Number of parameters.
         * @returns
         */
        getParamsFromCache(prefix, numParams) {
            return this.ctx.paramModuleFromCache(prefix, new Scalar(numParams, "int32")).getFunction("get_params")();
        }
        /**
         * Get parameters based on parameter names provided
         *
         * @param paramNames Names of the parameters.
         * @returns Parameters read.
         */
        getParamsFromCacheByName(paramNames) {
            return this.ctx.paramModuleFromCacheByName(paramNames).getFunction("get_params")();
        }
        /**
         * Get Tensor from cache.
         * @param name  The name of array.
         * @returns  The result.
         */
        tensorCacheGet(name) {
            return this.ctx.tensorCacheGet(name);
        }
        /**
         * Get Tensor from cache.
         * @param name  The name of array.
         * @returns  The result.
         */
        tensorCacheRemove(name) {
            return this.ctx.tensorCacheRemove(name);
        }
        /**
         * Update the tensor cache.
         * @param name The name of the array.
         * @param arr The content.
         */
        tensorCacheUpdate(name, arr, override = false) {
            this.ctx.tensorCacheUpdate(name, arr, this.scalar(override ? 1 : 0, "int32"));
        }
        /**
         * Clear the tensor cache.
         */
        tensorCacheClear() {
            this.ctx.tensorCacheClear();
        }
        fetchTensorCache(tensorCacheUrl_1, device_1) {
            return __awaiter(this, arguments, void 0, function* (tensorCacheUrl, device, cacheScopeOrOptions = "tvmjs", cacheType = "cache", signal) {
                var _a, _b, _c;
                let options;
                if (typeof cacheScopeOrOptions === "object" && cacheScopeOrOptions !== null) {
                    options = cacheScopeOrOptions;
                }
                else {
                    options = {
                        cacheScope: cacheScopeOrOptions,
                        signal: signal,
                    };
                }
                const cacheScope = (_a = options.cacheScope) !== null && _a !== void 0 ? _a : "tvmjs";
                const artifactCache = createArtifactCache(cacheScope, Object.assign(Object.assign({}, options), { cacheType: (_b = options.cacheType) !== null && _b !== void 0 ? _b : cacheType }));
                const effectiveSignal = (_c = options.signal) !== null && _c !== void 0 ? _c : signal;
                const jsonUrl = new URL("tensor-cache.json", tensorCacheUrl).href;
                const list = yield artifactCache.fetchWithCache(jsonUrl, "json", effectiveSignal);
                yield this.fetchTensorCacheInternal(tensorCacheUrl, list["records"], device, options.shardCache ?? artifactCache, effectiveSignal);
                this.cacheMetadata = Object.assign(Object.assign({}, this.cacheMetadata), list["metadata"]);
            });
        }
        /**
         * Consume a tensor-cache record synchronously.
         *
         * Keeping the borrowed record view local to this non-async helper avoids
         * capturing it across the caller's WebGPU synchronization point.
         */
        loadTensorCacheRecordData(shardBytes, rec, cpuArray, gpuArray) {
            const recBytes = getTensorCacheRecordBytes(shardBytes, rec);
            if (cpuArray !== undefined) {
                const isPackedBF16 = rec.format === "f32-to-bf16" && rec.dtype === "float32";
                if (isPackedBF16 && this.ctx.arrayDecodeBF16ToF32Inplace !== undefined) {
                    this.memory.storeRawBytes(cpuArray.getCPUDataAddress(), recBytes);
                    this.ctx.arrayDecodeBF16ToF32Inplace(cpuArray, new Scalar(recBytes.byteLength, "int64"));
                }
                else {
                    this.ctx.arrayDecodeStorage(cpuArray, recBytes, rec.format, rec.dtype);
                }
            }
            if (gpuArray !== undefined) {
                if (cpuArray === undefined) {
                    gpuArray.copyFromRawBytes(recBytes);
                }
                else {
                    gpuArray.copyFrom(cpuArray);
                }
            }
        }
        /** Return the exact byte size of a packed BF16 tensor. */
        getPackedBF16Bytes(shape) {
            let numElements = 1;
            for (const dim of shape) {
                if (!Number.isSafeInteger(dim) || dim < 0) {
                    throw new Error(`Invalid tensor dimension: ${dim}`);
                }
                numElements *= dim;
                if (!Number.isSafeInteger(numElements)) {
                    throw new Error("Tensor element count exceeds JavaScript's safe integer range");
                }
            }
            const nbytes = numElements * 2;
            if (!Number.isSafeInteger(nbytes)) {
                throw new Error("Packed BF16 size exceeds JavaScript's safe integer range");
            }
            return nbytes;
        }
        /**
         * Fetch list of Tensor into the TensorCache.
         *
         * @param tensorCacheUrl The cache url.
         * @param list The list of array data.
         * @param device The device to store the data to.
         * @param artifactCache The artifact cache
         * @param signal An optional AbortSignal to abort the fetch
         */
        fetchTensorCacheInternal(tensorCacheUrl, list, device, artifactCache, signal) {
            return __awaiter(this, void 0, void 0, function* () {
                const perf = getPerformance();
                const tstart = perf.now();
                let totalBytes = 0;
                for (let i = 0; i < list.length; ++i) {
                    totalBytes += list[i].nbytes;
                }
                let fetchedBytes = 0;
                let fetchedShards = 0;
                let timeElapsed = 0;
                const cacheOnly = yield artifactCache.hasAllKeys(list.map(key => new URL(key.dataPath, tensorCacheUrl).href));
                // `loading`: we have finished downloading (or already cacheOnly) and are loading onto WebGPU
                const reportCallback = (iter, loading = false) => {
                    // report
                    for (let j = 0; j < this.initProgressCallback.length; ++j) {
                        let text;
                        if (loading) {
                            text = "Loading model from cache[" + iter + "/" + list.length + "]: ";
                            text += Math.ceil(fetchedBytes / (1024 * 1024)).toString() + "MB loaded. ";
                            text += Math.floor(fetchedBytes * 100 / totalBytes).toString() + "% completed, ";
                            text += timeElapsed + " secs elapsed.";
                        }
                        else {
                            text = "Fetching param cache[" + iter + "/" + list.length + "]: ";
                            text += Math.ceil(fetchedBytes / (1024 * 1024)).toString() + "MB of weights cached. ";
                            text += Math.floor(fetchedBytes * 100 / totalBytes).toString() + "% completed, ";
                            text += timeElapsed + " secs elapsed.";
                            text += " It can take a while when we first visit this page to populate the cache.";
                            text += " Later refreshes will become faster.";
                        }
                        this.initProgressCallback[j]({
                            progress: fetchedBytes / totalBytes,
                            timeElapsed: timeElapsed,
                            text: text
                        });
                    }
                };
                for (let j = 0; j < this.initProgressCallback.length; ++j) {
                    this.initProgressCallback[j]({
                        progress: fetchedBytes / totalBytes,
                        timeElapsed: 0,
                        text: "Start to fetch params",
                    });
                }
                // First download all shards to cache parallely if not yet in cache
                const downloadCache = (start, end) => __awaiter(this, void 0, void 0, function* () {
                    // Download params [start, end) from `list`
                    for (let i = start; i < end; i++) {
                        const shard = list[i];
                        const dataUrl = new URL(shard.dataPath, tensorCacheUrl).href;
                        try {
                            yield artifactCache.addToCache(dataUrl, "arraybuffer", signal);
                        }
                        catch (err) {
                            this.env.logger("Error: Cannot fetch " + dataUrl + " err= " + err);
                            throw err;
                        }
                        timeElapsed = Math.ceil((perf.now() - tstart) / 1000);
                        fetchedBytes += shard.nbytes;
                        reportCallback(++fetchedShards, /*loading=*/ false);
                    }
                });
                // We launch 4 parallel for loops to limit the max concurrency to 4 download
                if (!cacheOnly) {
                    const loopSize = Math.floor(list.length / 4);
                    yield Promise.all([
                        downloadCache(0, loopSize),
                        downloadCache(loopSize, 2 * loopSize),
                        downloadCache(2 * loopSize, 3 * loopSize),
                        downloadCache(3 * loopSize, list.length)
                    ]);
                }
                // Reset for the loading phase to avoid double counting with download phase
                fetchedBytes = 0;
                fetchedShards = 0;
                // Then iteratively, load the shard from cache
                for (let i = 0; i < list.length; ++i) {
                    const shard = list[i];
                    const dataUrl = new URL(shard.dataPath, tensorCacheUrl).href;
                    let buffer;
                    try {
                        buffer = yield artifactCache.fetchWithCache(dataUrl, "arraybuffer", signal, shard.nbytes);
                    }
                    catch (err) {
                        this.env.logger("Error: Cannot fetch " + dataUrl + " err= " + err);
                        throw err;
                    }
                    const shardBytes = buffer instanceof Uint8Array ? buffer : new Uint8Array(buffer);
                    const shardRecords = shard.records;
                    for (let j = 0; j < shardRecords.length; ++j) {
                        let cpu_arr;
                        let gpu_arr;
                        try {
                            const rec = shardRecords[j];
                            const isPackedBF16 = rec.format === "f32-to-bf16" && rec.dtype === "float32";
                            if (isPackedBF16) {
                                const expectedBytes = this.getPackedBF16Bytes(rec.shape);
                                if (rec.nbytes !== expectedBytes) {
                                    throw new Error(`Packed BF16 record has ${rec.nbytes} bytes, ` +
                                        `but shape requires ${expectedBytes}`);
                                }
                            }
                            const directToWebGPU = device.deviceType === DeviceStrToEnum.webgpu &&
                                !isPackedBF16 &&
                                rec.nbytes % 4 === 0;
                            if (!directToWebGPU) {
                                cpu_arr = this.withNewScope(() => {
                                    return this.detachFromCurrentScope(this.empty(rec.shape, rec.dtype, this.cpu()));
                                });
                            }
                            if (device.deviceType !== DeviceStrToEnum.cpu) {
                                gpu_arr = this.withNewScope(() => {
                                    return this.detachFromCurrentScope(this.empty(rec.shape, rec.dtype, device));
                                });
                            }
                            this.loadTensorCacheRecordData(shardBytes, rec, cpu_arr, gpu_arr);
                            if (device.deviceType === DeviceStrToEnum.cpu) {
                                this.tensorCacheUpdate(rec.name, cpu_arr, false);
                            }
                            else {
                                yield device.sync();
                                this.tensorCacheUpdate(rec.name, gpu_arr, false);
                            }
                        }
                        catch (err) {
                            this.env.logger("Failed to load shard " + i + "'s record: " + JSON.stringify(shardRecords[j]) + "\n" +
                                "Error: " + err);
                            throw err;
                        }
                        finally {
                            cpu_arr === null || cpu_arr === void 0 ? void 0 : cpu_arr.dispose();
                            gpu_arr === null || gpu_arr === void 0 ? void 0 : gpu_arr.dispose();
                        }
                    }
                    fetchedBytes += shard.nbytes;
                    timeElapsed = Math.ceil((perf.now() - tstart) / 1000);
                    reportCallback(++fetchedShards, /*loading=*/ true);
                }
            });
        }
        /**
         * Create a new {@link Scalar} that can be passed to a PackedFunc.
         * @param value The number value.
         * @param dtype The dtype string.
         * @returns The created scalar.
         */
        scalar(value, dtype) {
            return new Scalar(value, dtype);
        }
        /**
         * Create a new {@link DLDevice}
         * @param deviceType The device type.
         * @param deviceId The device index.
         * @returns The created device.
         */
        device(deviceType, deviceId = 0) {
            return new DLDevice(deviceType, deviceId, this.lib);
        }
        /**
         * Create a new cpu {@link DLDevice}
         * @param deviceId The device index.
         */
        cpu(deviceId = 0) {
            return this.device("cpu", deviceId);
        }
        /**
         * Create a new webgpu {@link DLDevice}
         * @param deviceId The device index.
         */
        webgpu(deviceId = 0) {
            return this.device("webgpu", deviceId);
        }
        /**
         * Create an empty {@link Tensor} with given shape and dtype.
         *
         * @param shape The shape of the array.
         * @param dtype The data type of the array.
         * @param dev The device of the ndarray.
         * @returns The created ndarray.
         */
        empty(shape, dtype = "float32", dev = this.device("cpu", 0)) {
            shape = typeof shape === "number" ? [shape] : shape;
            return this.ctx.tensorEmpty(this.makeShapeTuple(shape), dtype, dev, null);
        }
        /**
         * Create am uniform {@link Tensor} with given shape.
         *
         * @param shape The shape of the array.
         * @param low The low value.
         * @param high The high value.
         * @param dev The device of the ndarray.
         * @returns The created ndarray.
         */
        uniform(shape, low, high, dev) {
            const ret = this.empty(shape, "float32", dev);
            const size = shape.reduce((a, b) => {
                return a * b;
            }, 1);
            const scale = high - low;
            const input = new Float32Array(size);
            for (let i = 0; i < input.length; ++i) {
                input[i] = low + this.rng.randomFloat() * scale;
            }
            return ret.copyFrom(input);
        }
        /**
         * Set the seed of the internal LinearCongruentialGenerator.
         */
        setSeed(seed) {
            this.rng.setSeed(seed);
        }
        /**
         * Get the state of the internal LinearCongruentialGenerator.
         */
        getRNGState() {
            return this.rng.getState();
        }
        /**
         * Restore the state of the internal LinearCongruentialGenerator.
         */
        setRNGState(state) {
            this.rng.setState(state);
        }
        /**
         * Sample index via top-p sampling.
         *
         * @param logits The input logits before normalization.
         * @param temperature  The temperature factor, will take argmax if temperature = 0.0
         * @param top_p The top_p
         * @returns The sampled index.
         */
        sampleTopPFromLogits(logits, temperature, top_p) {
            return this.ctx.sampleTopPFromLogits(logits, temperature, top_p, this.rng.randomFloat());
        }
        /**
         * Sample index via top-p sampling.
         *
         * @param prob The distribution, i.e. logits after `applySoftmaxWithTemperature()` is performed.
         * @param top_p The top_p
         * @returns The sampled index.
         */
        sampleTopPFromProb(prob, top_p) {
            return this.ctx.sampleTopPFromProb(prob, top_p, this.rng.randomFloat());
        }
        /**
         * Apply repetition penalty to the logits.
         * @param logits The input logits before penalty.
         * @param token_ids The appeared token ids.
         * @param penalty The penalty factor.
         */
        applyRepetitionPenalty(logits, token_ids, penalty) {
            return this.ctx.applyRepetitionPenalty(logits, token_ids, penalty);
        }
        /**
         * Apply presence and frequency penalty. This is an inplace operation.
         * @param logits The input logits before penalty.
         * @param token_ids The appeared token ids.
         * @param token_freqs The number of times each token has appeared since last PrefillStep.
         * token_freqs[i] is the frequency of token_ids[i], for all i. And all token_freqs should be >= 1.
         * @param presence_penalty The penalty factor.
         * @param frequency_penalty The penalty factor.
         */
        applyPresenceAndFrequencyPenalty(logits, token_ids, token_freqs, presence_penalty, frequency_penalty) {
            return this.ctx.applyPresenceAndFrequencyPenalty(logits, token_ids, token_freqs, presence_penalty, frequency_penalty);
        }
        /**
         * Apply softmax with temperature to the logits.
         * @param logits The input logits before softmax w/ temperature.
         * @param temperature The temperature factor.
         */
        applySoftmaxWithTemperature(logits, temperature) {
            return this.ctx.applySoftmaxWithTemperature(logits, temperature);
        }
        /**
         * Bind canvas to the current WebGPU context
         * @param canvas The canvas.
         */
        bindCanvas(canvas) {
            var _a;
            (_a = this.lib.webGPUContext) === null || _a === void 0 ? void 0 : _a.bindCanvas(canvas);
        }
        /**
         * Show image in canvas.
         *
         * @param dataRGBA Image array in height x width uint32 Tensor RGBA format on GPU.
         */
        showImage(dataRGBA) {
            var _a;
            if (dataRGBA.shape.length != 2) {
                throw Error("Require a height x width uint32 Tensor in RGBA" +
                    "get shape=" + dataRGBA.shape.toString() + " instead.");
            }
            if (dataRGBA.device.deviceType != DeviceStrToEnum.webgpu) {
                throw new Error("Can only run showImage on WebGPU array, " +
                    "get " + DeviceEnumToStr[dataRGBA.device.deviceType] + " instead.");
            }
            if (dataRGBA.dtype != "uint32") {
                throw Error("Require a height x width uint32 Tensor in RGBA, " +
                    "get " + dataRGBA.dtype + " instead.");
            }
            (_a = this.lib.webGPUContext) === null || _a === void 0 ? void 0 : _a.drawImageFromBuffer(dataRGBA.getDataPtr(), dataRGBA.shape[0], dataRGBA.shape[1]);
        }
        /**
         * Clear canvas
         */
        clearCanvas() {
            var _a;
            (_a = this.lib.webGPUContext) === null || _a === void 0 ? void 0 : _a.clearCanvas();
        }
        /**
         * Create an tuple {@link TVMArray} input array.
         *
         * The input array can be passed to tvm runtime function
         * and needs to b explicitly disposed.
         *
         * @param inputs The input array
         * @returns The result array.
         */
        makeTVMArray(inputs) {
            const CALL_STACK_LIMIT = 30000;
            const inputsLength = inputs.length;
            if (inputsLength <= CALL_STACK_LIMIT) {
                return this.ctx.arrayMake(...inputs);
            }
            // If too many elements, TypeScript would complain `Maximum call stack size exceeded`
            // So we make several arrays and concatenate them
            const listOfArrays = [];
            for (let begin = 0; begin < inputsLength; begin += CALL_STACK_LIMIT) {
                const end = Math.min(inputsLength, begin + CALL_STACK_LIMIT);
                const chunk = inputs.slice(begin, end);
                listOfArrays.push(this.ctx.arrayMake(...chunk));
            }
            return this.ctx.arrayConcat(...listOfArrays);
        }
        /**
         * Join a sequence of Tensors that represent embeddings.
          * @param embeddings A list of embeddings in Tensors, each array i has shape (m_i, hidden_size).
         * @returns An Tensor of shape (\sum_{i} {m}, hidden_size)
         */
        concatEmbeddings(embeddings) {
            // 1. Check shape validity
            const hidden_size = embeddings[0].shape[1];
            embeddings.forEach((input) => {
                if (input.shape.length !== 2 || input.shape[1] !== hidden_size) {
                    throw new Error("Expect embeddings to concatenate have shape (m_i, hidden_size).");
                }
            });
            // 2. Call global func
            if (this.ctx.concatEmbeddings === undefined) {
                throw new Error("Global function tvmjs.runtime.ConcatEmbeddings was " +
                    "not found, but called concatEmbeddings.");
            }
            return this.ctx.concatEmbeddings(...embeddings);
        }
        /**
         * Create a shape tuple to pass to runtime.
         * @param shape The shape .
         * @returns The created shape tuple.
         */
        makeShapeTuple(shape) {
            const key = CacheState.computeShapeKey(shape);
            const cachedTuple = this.cacheState.shapeCache.get(key, () => {
                const shapeArray = shape.map((value) => new Scalar(value, "int"));
                const tuple = this.ctx.makeShapeTuple(...shapeArray);
                // Detach from scope so the cached object survives across scopes.
                this.detachFromCurrentScope(tuple);
                return tuple;
            });
            // The cache owns its wrapper and may release it on eviction. Give the
            // caller an independent strong reference with the usual scope lifetime.
            const handle = cachedTuple.getHandle();
            this.lib.checkCall(this.lib.exports.TVMFFIObjectIncRef(handle));
            const callerTuple = new TVMObject(handle, this.lib, this.ctx);
            try {
                return this.attachToCurrentScope(callerTuple);
            }
            catch (err) {
                callerTuple.dispose();
                throw err;
            }
        }
        /**
         * Get type index from type key.
         * @param typeKey The type key.
         * @returns The corresponding type index.
         */
        typeKey2Index(typeKey) {
            const stack = this.lib.getOrAllocCallStack();
            try {
                const typeKeyOffset = stack.allocByteArrayForString(typeKey);
                const outOffset = stack.allocPtrArray(1);
                const outPtr = stack.ptrFromOffset(outOffset);
                stack.commitToWasmMemory(outOffset);
                this.lib.checkCall(this.lib.exports.TVMFFITypeKeyToIndex(stack.ptrFromOffset(typeKeyOffset), outPtr));
                return this.memory.loadU32(outPtr);
            }
            finally {
                this.lib.recycleCallStack(stack);
            }
        }
        /**
         * Register an object constructor.
         * @param typeKey The name of the function.
         * @param func Function to be registered.
         * @param override Whether overwrite function in existing registry.
         */
        registerObjectConstructor(typeKey, func, override = false) {
            const typeIndex = this.typeKey2Index(typeKey);
            if (this.objFactory.has(typeIndex)) {
                if (!override) {
                    throw new Error("Type " + typeKey + " already registered");
                }
            }
            this.objFactory.set(typeIndex, func);
        }
        /**
         * Wrap a function obtained from tvm runtime as AsyncPackedFunc
         * through the asyncify mechanism
         *
         * You only need to call it if the function may contain callback into async
         * JS function via asynctify. A common one can be GPU synchronize.
         *
         * It is always safe to wrap any function as Asynctify, however you do need
         * to make sure you use await when calling the funciton.
         *
         * @param func The PackedFunc.
         * @returns The wrapped AsyncPackedFunc
         */
        wrapAsyncifyPackedFunc(func) {
            let callInProgress = false;
            let disposeRequested = false;
            const asyncFunc = ((...args) => __awaiter(this, void 0, void 0, function* () {
                if (this.asyncifyCallInProgress) {
                    throw new Error("Another Asyncify packed function is already running");
                }
                if (disposeRequested || func._tvmPackedCell.getHandle(false) === 0) {
                    throw new Error("Asyncify packed function has already been disposed");
                }
                callInProgress = true;
                this.asyncifyCallInProgress = true;
                let frame;
                try {
                    frame = this.preparePackedCall(func._tvmPackedCell, args);
                    // Every rewind must enter TVMFFIFunctionCall with the same argument and
                    // return storage.  In particular, the Wasm stack may retain pointers
                    // into transient byte arguments while its execution is suspended.
                    const run = this.asyncifyHandler.wrapExport(() => this.invokePackedCall(frame), () => this.retainPackedCall(frame));
                    return yield run();
                }
                finally {
                    try {
                        if (frame !== undefined) {
                            this.releasePackedCall(frame);
                        }
                    }
                    finally {
                        callInProgress = false;
                        this.asyncifyCallInProgress = false;
                        if (disposeRequested) {
                            func.dispose();
                        }
                    }
                }
            }));
            asyncFunc.dispose = () => {
                if (func._tvmPackedCell.getHandle(false) === 0 || disposeRequested) {
                    return;
                }
                if (callInProgress) {
                    disposeRequested = true;
                }
                else {
                    func.dispose();
                }
            };
            asyncFunc._tvmPackedCell = func._tvmPackedCell;
            return asyncFunc;
        }
        /**
         * Register async function as asynctify callable in global environment.
         *
         * @param name The name of the function.
         * @param func function to be registered.
         * @param override Whether overwrite function in existing registry.
         *
          * Note: This function is handled via asynctify mechanism.
         * The wasm needs to be compiled with Asynctify
         */
        registerAsyncifyFunc(name, func, override = false) {
            const asyncWrapped = this.asyncifyHandler.wrapImport(func);
            this.registerFunc(name, asyncWrapped, override);
        }
        /**
         * Register an asyncfunction to be global function in the server.
         *
         * @param name The name of the function.
         * @param func function to be registered.
         * @param override Whether overwrite function in existing registry.
         *
          * Note: The async function will only be used for serving remote calls in the rpc.
         * These functions contains explicit continuation
         */
        registerAsyncServerFunc(name, func, override = false) {
            const asyncVariant = (...args) => {
                const fargs = args.slice(0, args.length - 1);
                // need to keep it alive until callback is fulfilled.
                const callback = this.detachFromCurrentScope(args[args.length - 1]);
                const promise = func(...fargs);
                const onFulfilled = (rv) => {
                    callback(this.scalar(AsyncCallbackCode.kReturn, "int32"), rv);
                    callback.dispose();
                };
                const onRejected = (reason) => {
                    callback(this.scalar(AsyncCallbackCode.kException, "int32"), reason.toString());
                    callback.dispose();
                };
                promise.then(onFulfilled, onRejected);
            };
            this.registerFunc("__async." + name, asyncVariant, override);
        }
        /**
         * Asynchronously load webgpu pipelines when possible.
         * @param mod The input module.
         */
        asyncLoadWebGPUPipelines(mod) {
            return __awaiter(this, void 0, void 0, function* () {
                if (this.lib.webGPUContext === undefined)
                    throw Error("WebGPU not initialied");
                const webgpuContext = this.lib.webGPUContext;
                this.beginScope();
                const fmap_str = mod.getFunction("webgpu.get_fmap", true)();
                const fmap = JSON.parse(fmap_str);
                const fGetShader = this.detachFromCurrentScope(mod.getFunction("webgpu.get_shader"));
                const fUpdatePrebuild = this.detachFromCurrentScope(mod.getFunction("webgpu.update_prebuild"));
                this.endScope();
                const perf = getPerformance();
                const tstart = perf.now();
                let tlastReport = tstart;
                let finishCounter = 0;
                const fmapEntries = Object.entries(fmap);
                let allEvents = Promise.resolve();
                for (const [key, finfo] of fmapEntries) {
                    const code = fGetShader(key);
                    assert(key === finfo.name);
                    const event = webgpuContext.createShaderAsync(finfo, code).then((func) => {
                        this.beginScope();
                        fUpdatePrebuild(key, func);
                        this.endScope();
                    }).then(() => {
                        finishCounter += 1;
                        const tend = perf.now();
                        // skip report if gap is smaller than 1000
                        if ((tend - tlastReport) < 1000 && finishCounter != fmapEntries.length) {
                            return;
                        }
                        tlastReport = tend;
                        const timeElapsed = Math.ceil((perf.now() - tstart) / 1000);
                        // report
                        for (let j = 0; j < this.initProgressCallback.length; ++j) {
                            const progress = finishCounter / fmapEntries.length;
                            let text = "Loading GPU shader modules[" + finishCounter + "/" + fmapEntries.length + "]: ";
                            text += Math.floor(progress * 100).toString() + "% completed, ";
                            text += timeElapsed + " secs elapsed.";
                            this.initProgressCallback[j]({
                                progress: progress,
                                timeElapsed: timeElapsed,
                                text: text
                            });
                        }
                    });
                    allEvents = Promise.all([allEvents, event]).then(() => { });
                }
                yield allEvents;
                assert(finishCounter === fmapEntries.length);
            });
        }
        /**
         * Initialize webgpu in the runtime.
         * @param device The given GPU device.
         */
        initWebGPU(device) {
            device.addEventListener("uncapturederror", (event) => {
                console.error("A WebGPU error was not captured: ", event);
            });
            device.lost.then((info) => {
                if (this.deviceLostIsError && this.autoDisposeOnDeviceLost) {
                    console.error("Device lost, calling Instance.dispose(). Please initialize again. ", info);
                    this.dispose();
                }
            });
            this.deviceLostIsError = true;
            const webGPUContext = new WebGPUContext(this.memory, device);
            this.registerFunc("wasm.WebGPUDeviceAPI", (name) => {
                return webGPUContext.getDeviceAPI(name);
            });
            this.registerFunc("wasm.WebGPUCreateShader", (info, code) => {
                const finfo = JSON.parse(info);
                return webGPUContext.createShader(finfo, code);
            });
            this.registerAsyncServerFunc("wasm.WebGPUWaitForTasks", () => __awaiter(this, void 0, void 0, function* () {
                yield webGPUContext.sync();
            }));
            if (this.asyncifyHandler.enabled()) {
                this.registerAsyncifyFunc("__asyncify.WebGPUWaitForTasks", () => __awaiter(this, void 0, void 0, function* () {
                    yield webGPUContext.sync();
                }));
            }
            this.lib.webGPUContext = webGPUContext;
        }
        /**
         * Configure automatic disposal after WebGPU device loss.
         *
         * External owners should disable automatic disposal after initialization if
         * they serialize disposal with active runtime calls.
         * @param enabled Whether device loss should immediately dispose this instance.
         */
        setDeviceLostAutoDispose(enabled) {
            this.autoDisposeOnDeviceLost = enabled;
        }
        /** Register all object factory */
        registerObjectFactoryFuncs() {
            this.registerObjectConstructor("ffi.Array", (handle, lib, ctx) => {
                return new TVMArray(handle, lib, ctx);
            });
            this.registerObjectConstructor("ffi.Module", (handle, lib, ctx) => {
                return new Module(handle, lib, ctx);
            });
        }
        /** Register global packed functions needed by the backend to the env. */
        registerEnvGlobalPackedFuncs() {
            // Register the timer function to enable the time_evaluator.
            const perf = getPerformance();
            // Helper function to time the finvoke
            const timeExecution = (finvoke, dev, nstep, repeat, minRepeatMs, limitZeroTimeIterations, cooldownIntervalMs, repeatsToCooldown) => __awaiter(this, void 0, void 0, function* () {
                // detach and explicit dispose when tasks is fullfilled
                // the promise will immediately return and we need to makesure
                // finvoke do not get recycled.
                this.ctx.detachFromCurrentScope(finvoke);
                finvoke(this.scalar(1, "int32"));
                yield dev.sync();
                const result = [];
                let setupNumber = nstep;
                for (let i = 0; i < repeat; ++i) {
                    let durationMs = 0.0;
                    let absoluteZeroTimes = 0;
                    do {
                        if (durationMs > 0.0) {
                            const golden_ratio = 1.618;
                            setupNumber = Math.floor(Math.max(minRepeatMs / (durationMs / setupNumber) + 1, setupNumber * golden_ratio));
                        }
                        const tstart = perf.now();
                        finvoke(this.scalar(setupNumber, "int32"));
                        yield dev.sync();
                        const tend = perf.now();
                        durationMs = tend - tstart;
                        if (durationMs === 0) {
                            absoluteZeroTimes++;
                        }
                    } while (durationMs < minRepeatMs && absoluteZeroTimes < limitZeroTimeIterations);
                    const speed = durationMs / setupNumber / 1000;
                    result.push(speed);
                    if (cooldownIntervalMs > 0.0 && (i % repeatsToCooldown) === 0) {
                        yield new Promise(r => setTimeout(r, cooldownIntervalMs));
                    }
                }
                const ret = new Float64Array(result.length);
                ret.set(result);
                // dispose finvoke
                finvoke.dispose();
                return new Uint8Array(ret.buffer);
            });
            const addOne = (x) => __awaiter(this, void 0, void 0, function* () {
                yield new Promise(resolve => setTimeout(resolve, 100));
                return x + 1;
            });
            this.registerAsyncServerFunc("wasm.TimeExecution", timeExecution);
            this.registerAsyncServerFunc("testing.asyncAddOne", addOne);
        }
        createPackedFuncFromSafeCallType(func) {
            let findex = this.env.packedCFuncTable.length;
            if (this.env.packedCFuncTableFreeId.length != 0) {
                findex = this.env.packedCFuncTableFreeId.pop();
            }
            else {
                this.env.packedCFuncTable.push(undefined);
            }
            this.env.packedCFuncTable[findex] = func;
            const stack = this.lib.getOrAllocCallStack();
            try {
                const outOffset = stack.allocPtrArray(1);
                const outPtr = stack.ptrFromOffset(outOffset);
                this.lib.checkCall(this.exports
                    .TVMFFIWasmFunctionCreate(findex, outPtr));
                return this.makePackedFunc(this.memory.loadPointer(outPtr));
            }
            finally {
                this.lib.recycleCallStack(stack);
            }
        }
        /**
         * Set packed function arguments into the location indicated by argsValue and argsCode.
         * Allocate new temporary space from the stack if necessary.
         *
          * @param stack The call stack.
         * @param args  The input arguments.
         * @param packedArgs The offset of packedArgs.
         */
        setPackedArguments(stack, args, packedArgs, wasmByteSources) {
            for (let i = 0; i < args.length; ++i) {
                let val = args[i];
                const tp = typeof val;
                const argOffset = packedArgs + i * 16 /* SizeOf.TVMFFIAny */;
                const argTypeIndexOffset = argOffset;
                const argZeroPaddingOffset = argOffset + 4 /* SizeOf.I32 */;
                const argValueOffset = argOffset + 4 /* SizeOf.I32 */ * 2;
                // Convert string[] to a TVMArray of, hence treated as a TVMObject
                if (val instanceof Array && val.every(e => typeof e === "string")) {
                    const tvmStringArray = [];
                    val.forEach(e => { tvmStringArray.push(e); });
                    val = this.makeTVMArray(tvmStringArray);
                }
                // clear off the extra zero padding before ptr storage
                stack.storeI32(argZeroPaddingOffset, 0);
                // clear off the extra zero padding after ptr storage
                stack.storeI32(argValueOffset + 4 /* SizeOf.I32 */, 0);
                if (val instanceof Tensor) {
                    if (!val.isView) {
                        stack.storeI32(argTypeIndexOffset, 70 /* TypeIndex.kTVMFFITensor */);
                        stack.storePtr(argValueOffset, val.getHandle());
                    }
                    else {
                        stack.storeI32(argTypeIndexOffset, 7 /* TypeIndex.kTVMFFIDLTensorPtr */);
                        stack.storePtr(argValueOffset, val.getHandle());
                    }
                }
                else if (val instanceof Scalar) {
                    if (val.dtype.startsWith("int") || val.dtype.startsWith("uint")) {
                        stack.storeI32(argTypeIndexOffset, 1 /* TypeIndex.kTVMFFIInt */);
                        stack.storeI64(argValueOffset, val.value);
                    }
                    else if (val.dtype.startsWith("float")) {
                        stack.storeI32(argTypeIndexOffset, 3 /* TypeIndex.kTVMFFIFloat */);
                        stack.storeF64(argValueOffset, val.value);
                    }
                    else {
                        assert(val.dtype === "handle", "Expect handle");
                        stack.storeI32(argTypeIndexOffset, 4 /* TypeIndex.kTVMFFIOpaquePtr */);
                        stack.storePtr(argValueOffset, val.value);
                    }
                }
                else if (val instanceof DLDevice) {
                    stack.storeI32(argTypeIndexOffset, 6 /* TypeIndex.kTVMFFIDevice */);
                    stack.storeI32(argValueOffset, val.deviceType);
                    stack.storeI32(argValueOffset + 4 /* SizeOf.I32 */, val.deviceId);
                }
                else if (tp === "boolean") {
                    stack.storeI32(argTypeIndexOffset, 2 /* TypeIndex.kTVMFFIBool */);
                    stack.storeI64(argValueOffset, val ? 1 : 0);
                }
                else if (tp === "number") {
                    stack.storeI32(argTypeIndexOffset, 3 /* TypeIndex.kTVMFFIFloat */);
                    stack.storeF64(argValueOffset, val);
                }
                else if (tp === "function" && val.hasOwnProperty("_tvmPackedCell")) {
                    stack.storePtr(argValueOffset, val._tvmPackedCell.getHandle());
                    stack.storeI32(argTypeIndexOffset, 68 /* TypeIndex.kTVMFFIFunction */);
                }
                else if (val === null || val === undefined) {
                    stack.storeI32(argTypeIndexOffset, 0 /* TypeIndex.kTVMFFINone */);
                    stack.storePtr(argValueOffset, 0);
                }
                else if (tp === "string") {
                    stack.storeI32(argTypeIndexOffset, 8 /* TypeIndex.kTVMFFIRawStr */);
                    stack.allocThenSetArgString(argValueOffset, val);
                }
                else if (val instanceof Uint8Array) {
                    stack.storeI32(argTypeIndexOffset, 9 /* TypeIndex.kTVMFFIByteArrayPtr */);
                    stack.allocThenSetArgBytes(argValueOffset, val, wasmByteSources === null || wasmByteSources === void 0 ? void 0 : wasmByteSources[i]);
                }
                else if (val instanceof Function) {
                    val = this.toPackedFuncInternal(val, false);
                    stack.tempArgs.push(val);
                    stack.storeI32(argTypeIndexOffset, 68 /* TypeIndex.kTVMFFIFunction */);
                    stack.storePtr(argValueOffset, val._tvmPackedCell.getHandle());
                }
                else if (val instanceof Module) {
                    stack.storeI32(argTypeIndexOffset, 73 /* TypeIndex.kTVMFFIModule */);
                    stack.storePtr(argValueOffset, val.getHandle());
                }
                else if (val instanceof TVMObject) {
                    stack.storeI32(argTypeIndexOffset, val.typeIndex());
                    stack.storePtr(argValueOffset, val.getHandle());
                }
                else {
                    throw new Error("Unsupported argument type " + tp + " value=`" + val.toString() + "`");
                }
            }
        }
        wrapJSFuncAsSafeCallType(func) {
            const lib = this.lib;
            return (self, packedArgs, numArgs, ret) => {
                let rv;
                try {
                    // use scope to track js values.
                    this.ctx.beginScope();
                    try {
                        const jsArgs = [];
                        for (let i = 0; i < numArgs; ++i) {
                            const argPtr = packedArgs + i * 16 /* SizeOf.TVMFFIAny */;
                            const typeIndex = lib.memory.loadI32(argPtr);
                            if (typeIndex >= 8 /* TypeIndex.kTVMFFIRawStr */) {
                                // NOTE: the following code have limitations in asyncify mode.
                                // The reason is that the TVMFFIAnyViewToOwnedAny will simply
                                // get skipped during the rewinding process, causing memory failure
                                if (!this.asyncifyHandler.isNormalStackState()) {
                                    throw Error("Cannot handle str/object argument callback in asyncify mode");
                                }
                                lib.checkCall(lib.exports.TVMFFIAnyViewToOwnedAny(argPtr, argPtr));
                            }
                            jsArgs.push(this.retValueToJS(argPtr, true));
                        }
                        rv = func(...jsArgs);
                    }
                    finally {
                        // recycle all js object values created for the callback.
                        this.ctx.endScope();
                    }
                    if (rv !== undefined && rv !== null) {
                        const wasmByteSources = this.captureWasmByteSources([rv]);
                        const stack = lib.getOrAllocCallStack();
                        try {
                            const argOffset = stack.allocRawBytes(16 /* SizeOf.TVMFFIAny */);
                            this.setPackedArguments(stack, [rv], argOffset, wasmByteSources);
                            stack.commitToWasmMemory();
                            const argPtr = stack.ptrFromOffset(argOffset);
                            lib.checkCall(lib.exports.TVMFFIAnyViewToOwnedAny(argPtr, ret));
                        }
                        finally {
                            lib.recycleCallStack(stack);
                        }
                    }
                    return 0;
                }
                catch (error) {
                    try {
                        this.setCallbackError(error);
                    }
                    catch (reportError) {
                        this.env.logger(`Failed to report JS callback error: ${String(reportError)}`);
                    }
                    return -1;
                }
            };
        }
        setCallbackError(error) {
            const errKind = "JSCallbackError";
            const errMsg = error instanceof Error ? error.message : String(error);
            const errKindBytes = StringToUint8Array(errKind);
            const errMsgBytes = StringToUint8Array(errMsg);
            const stack = this.lib.getOrAllocCallStack();
            try {
                const errKindOffset = stack.allocRawBytes(errKindBytes.byteLength);
                stack.storeRawBytes(errKindOffset, errKindBytes);
                const errMsgOffset = stack.allocRawBytes(errMsgBytes.byteLength);
                stack.storeRawBytes(errMsgOffset, errMsgBytes);
                stack.commitToWasmMemory();
                this.lib.exports.TVMFFIErrorSetRaisedFromCStr(stack.ptrFromOffset(errKindOffset), stack.ptrFromOffset(errMsgOffset));
            }
            finally {
                this.lib.recycleCallStack(stack);
            }
        }
        makePackedFunc(handle) {
            const cell = new PackedFuncCell(handle, this.lib, this.ctx);
            const packedFunc = (...args) => {
                const frame = this.preparePackedCall(cell, args);
                try {
                    return this.invokePackedCall(frame);
                }
                finally {
                    this.releasePackedCall(frame);
                }
            };
            // Attach attributes to the function type.
            // This is because javascript do not allow us to overload call.
            const ret = packedFunc;
            ret.dispose = () => {
                cell.dispose();
            };
            ret._tvmPackedCell = cell;
            return ret;
        }
        preparePackedCall(cell, args) {
            // Capture Wasm-backed views before either call-stack or transient
            // allocation can grow memory and detach them.
            const wasmByteSources = this.captureWasmByteSources(args);
            const stack = this.lib.getOrAllocCallStack();
            try {
                const argsOffset = stack.allocRawBytes(16 /* SizeOf.TVMFFIAny */ * args.length);
                this.setPackedArguments(stack, args, argsOffset, wasmByteSources);
                const retOffset = stack.allocRawBytes(16 /* SizeOf.TVMFFIAny */);
                // pre-store the result to be null
                stack.storeI32(retOffset, 0 /* TypeIndex.kTVMFFINone */);
                // clear off the extra zero padding before ptr storage
                stack.storeI32(retOffset + 4 /* SizeOf.I32 */, 0);
                stack.commitToWasmMemory();
                return {
                    cell,
                    stack,
                    argsOffset,
                    numArgs: args.length,
                    retOffset,
                    released: false,
                };
            }
            catch (error) {
                this.lib.recycleCallStack(stack);
                throw error;
            }
        }
        /**
         * Take an extra reference on the function once a call has suspended.
         *
         * While the Wasm stack is unwound, other JavaScript can dispose the
         * function through another wrapper. The frame keeps the callee alive
         * until the rewound call finishes. Synchronous calls do not take it.
         */
        retainPackedCall(frame) {
            if (frame.released || frame.retainedCell !== undefined) {
                return;
            }
            const handle = frame.cell.getHandle();
            this.lib.checkCall(this.exports.TVMFFIObjectIncRef(handle));
            frame.retainedCell = new PackedFuncCell(handle, this.lib, this.ctx);
        }
        invokePackedCall(frame) {
            var _a;
            if (frame.released) {
                throw new Error("Cannot invoke a released packed-call frame");
            }
            this.lib.checkCall(this.exports.TVMFFIFunctionCall(((_a = frame.retainedCell) !== null && _a !== void 0 ? _a : frame.cell).getHandle(), frame.stack.ptrFromOffset(frame.argsOffset), frame.numArgs, frame.stack.ptrFromOffset(frame.retOffset)));
            if (!this.asyncifyHandler.isNormalStackState()) {
                return undefined;
            }
            return this.retValueToJS(frame.stack.ptrFromOffset(frame.retOffset), false);
        }
        releasePackedCall(frame) {
            var _a;
            if (!frame.released) {
                frame.released = true;
                try {
                    this.lib.recycleCallStack(frame.stack);
                }
                finally {
                    (_a = frame.retainedCell) === null || _a === void 0 ? void 0 : _a.dispose();
                }
            }
        }
        captureWasmByteSources(args) {
            const wasmBuffer = this.memory.memory.buffer;
            let sources;
            for (let i = 0; i < args.length; ++i) {
                const arg = args[i];
                if (arg instanceof Uint8Array && arg.buffer === wasmBuffer) {
                    if (sources === undefined) {
                        sources = new Array(args.length);
                    }
                    sources[i] = {
                        buffer: wasmBuffer,
                        byteOffset: arg.byteOffset,
                        byteLength: arg.byteLength,
                    };
                }
            }
            return sources;
        }
        /**
         * Creaye return value of the packed func. The value us auto-tracked for dispose.
         * @param resultAnyPtr The location of rvalue
         * @param callbackArg Whether it is being used in callbackArg.
         * @returns The JS value.
         */
        retValueToJS(resultAnyPtr, callbackArg) {
            const typeIndex = this.memory.loadI32(resultAnyPtr);
            const valuePtr = resultAnyPtr + 4 /* SizeOf.I32 */ * 2;
            switch (typeIndex) {
                case 0 /* TypeIndex.kTVMFFINone */: return undefined;
                case 2 /* TypeIndex.kTVMFFIBool */:
                    return this.memory.loadI64(valuePtr) != 0;
                case 1 /* TypeIndex.kTVMFFIInt */:
                    return this.memory.loadI64(valuePtr);
                case 3 /* TypeIndex.kTVMFFIFloat */:
                    return this.memory.loadF64(valuePtr);
                case 4 /* TypeIndex.kTVMFFIOpaquePtr */: {
                    return this.memory.loadPointer(valuePtr);
                }
                case 70 /* TypeIndex.kTVMFFITensor */: {
                    return this.ctx.attachToCurrentScope(new Tensor(this.memory.loadPointer(valuePtr), this.lib, this.ctx, false));
                }
                case 7 /* TypeIndex.kTVMFFIDLTensorPtr */: {
                    assert(callbackArg);
                    // no need to attach as we are only looking at view
                    return new Tensor(this.memory.loadPointer(valuePtr), this.lib, this.ctx, true);
                }
                case 68 /* TypeIndex.kTVMFFIFunction */: {
                    return this.ctx.attachToCurrentScope(this.makePackedFunc(this.memory.loadPointer(valuePtr)));
                }
                case 6 /* TypeIndex.kTVMFFIDevice */: {
                    const deviceType = this.memory.loadI32(valuePtr);
                    const deviceId = this.memory.loadI32(valuePtr + 4 /* SizeOf.I32 */);
                    return this.device(deviceType, deviceId);
                }
                case 5 /* TypeIndex.kTVMFFIDataType */: {
                    // simply return dtype as tring to keep things simple
                    this.lib.checkCall(this.lib.exports.TVMFFIDataTypeToString(valuePtr, valuePtr));
                    const strObjPtr = this.memory.loadPointer(valuePtr);
                    const result = this.memory.loadByteArrayAsString(strObjPtr + 24 /* SizeOf.ObjectHeader */);
                    this.lib.checkCall(this.lib.exports.TVMFFIObjectDecRef(strObjPtr));
                    return result;
                }
                case 11 /* TypeIndex.kTVMFFISmallStr */: {
                    return this.memory.loadSmallStr(resultAnyPtr);
                }
                case 65 /* TypeIndex.kTVMFFIStr */: {
                    const strObjPtr = this.memory.loadPointer(valuePtr);
                    const result = this.memory.loadByteArrayAsString(strObjPtr + 24 /* SizeOf.ObjectHeader */);
                    this.lib.checkCall(this.lib.exports.TVMFFIObjectDecRef(strObjPtr));
                    return result;
                }
                case 12 /* TypeIndex.kTVMFFISmallBytes */: {
                    return this.memory.loadSmallBytes(resultAnyPtr);
                }
                case 66 /* TypeIndex.kTVMFFIBytes */: {
                    const bytesObjPtr = this.memory.loadPointer(valuePtr);
                    const result = this.memory.loadByteArrayAsBytes(bytesObjPtr + 24 /* SizeOf.ObjectHeader */);
                    this.lib.checkCall(this.lib.exports.TVMFFIObjectDecRef(bytesObjPtr));
                    return result;
                }
                default: {
                    if (typeIndex >= 64 /* TypeIndex.kTVMFFIStaticObjectBegin */) {
                        const obj = new TVMObject(this.memory.loadPointer(valuePtr), this.lib, this.ctx);
                        const func = this.objFactory.get(obj.typeIndex());
                        if (func != undefined) {
                            return this.ctx.attachToCurrentScope(func(obj.getHandle(), this.lib, this.ctx));
                        }
                        else {
                            return this.ctx.attachToCurrentScope(obj);
                        }
                    }
                    else {
                        throw new Error("Unsupported return type code=" + typeIndex);
                    }
                }
            }
        }
    }
    /**
     * Asynchrously instantiate a new {@link Instance}.
     *
     * importObject can also be a {@link LibraryProvider} object,
     * a WASI object, or an object containing wasmLibraryProvider field.
     * We can take benefit of syslib implementations from the Emscripten
     * by passing its generated js Module as the imports.
     *
     * @param bufferSource The source to be compiled.
     * @param importObject The import objects.
     * @param logger The system logger.
     */
    function instantiate(bufferSource, importObject = {}, logger = console.log) {
        const env = new Environment(importObject, logger);
        return WebAssembly.instantiate(bufferSource, env.imports).then((result) => {
            return new Instance(result.module, {}, result.instance, env);
        });
    }

    /*
     * Licensed to the Apache Software Foundation (ASF) under one
     * or more contributor license agreements.  See the NOTICE file
     * distributed with this work for additional information
     * regarding copyright ownership.  The ASF licenses this file
     * to you under the Apache License, Version 2.0 (the
     * "License"); you may not use this file except in compliance
     * with the License.  You may obtain a copy of the License at
     *
     *   http://www.apache.org/licenses/LICENSE-2.0
     *
     * Unless required by applicable law or agreed to in writing,
     * software distributed under the License is distributed on an
     * "AS IS" BASIS, WITHOUT WARRANTIES OR CONDITIONS OF ANY
     * KIND, either express or implied.  See the License for the
     * specific language governing permissions and limitations
     * under the License.
     */
    var RPCServerState;
    (function (RPCServerState) {
        RPCServerState[RPCServerState["InitHeader"] = 0] = "InitHeader";
        RPCServerState[RPCServerState["InitHeaderKey"] = 1] = "InitHeaderKey";
        RPCServerState[RPCServerState["InitServer"] = 2] = "InitServer";
        RPCServerState[RPCServerState["WaitForCallback"] = 3] = "WaitForCallback";
        RPCServerState[RPCServerState["ReceivePacketHeader"] = 4] = "ReceivePacketHeader";
        RPCServerState[RPCServerState["ReceivePacketBody"] = 5] = "ReceivePacketBody";
    })(RPCServerState || (RPCServerState = {}));
    /** RPC magic header */
    const RPC_MAGIC = 0xff271;
    /**
     * An utility class to read from binary bytes.
     */
    class ByteStreamReader {
        constructor(bytes) {
            this.offset = 0;
            this.bytes = bytes;
        }
        readU32() {
            const i = this.offset;
            const b = this.bytes;
            const val = b[i] | (b[i + 1] << 8) | (b[i + 2] << 16) | (b[i + 3] << 24);
            this.offset += 4;
            return val;
        }
        readU64() {
            const val = this.readU32();
            this.offset += 4;
            return val;
        }
        readByteArray() {
            const len = this.readU64();
            assert(this.offset + len <= this.bytes.byteLength);
            const ret = new Uint8Array(len);
            ret.set(this.bytes.slice(this.offset, this.offset + len));
            this.offset += len;
            return ret;
        }
    }
    /**
     * A websocket based RPC
     */
    class RPCServer {
        constructor(url, key, getImports, logger = console.log, tensorCacheUrl = "", tensorCacheDevice = "cpu", initProgressCallback = undefined, asyncOnServerLoad = undefined) {
            this.state = RPCServerState.InitHeader;
            this.pendingSend = Promise.resolve();
            this.inst = undefined;
            this.globalObjects = [];
            this.currPacketLength = 0;
            this.remoteKeyLength = 0;
            this.pendingBytes = 0;
            this.buffredBytes = 0;
            this.messageQueue = [];
            this.url = url;
            this.key = key;
            this.name = "WebSocketRPCServer[" + this.key + "]: ";
            this.getImports = getImports;
            this.logger = logger;
            this.tensorCacheUrl = tensorCacheUrl;
            this.tensorCacheDevice = tensorCacheDevice;
            this.initProgressCallback = initProgressCallback;
            this.asyncOnServerLoad = asyncOnServerLoad;
            this.checkLittleEndian();
            this.socket = createWebSocket(url);
            this.socket.binaryType = "arraybuffer";
            this.socket.addEventListener("open", (event) => {
                return this.onOpen(event);
            });
            this.socket.addEventListener("message", (event) => {
                return this.onMessage(event);
            });
            this.socket.addEventListener("close", (event) => {
                return this.onClose(event);
            });
        }
        onClose(_event) {
            if (this.inst !== undefined) {
                this.globalObjects.forEach(obj => {
                    obj.dispose();
                });
                this.log(this.inst.runtimeStatsText());
                this.inst.dispose();
            }
            if (this.state === RPCServerState.ReceivePacketHeader) {
                this.log("Closing the server in clean state");
                this.log("Automatic reconnecting..");
                new RPCServer(this.url, this.key, this.getImports, this.logger, this.tensorCacheUrl, this.tensorCacheDevice, this.initProgressCallback, this.asyncOnServerLoad);
            }
            else {
                this.log("Closing the server, final state=" + this.state);
            }
        }
        onOpen(_event) {
            // Send the headers
            let bkey = StringToUint8Array("server:" + this.key);
            bkey = bkey.slice(0, bkey.length - 1);
            const intbuf = new Int32Array(1);
            intbuf[0] = RPC_MAGIC;
            this.socket.send(intbuf);
            intbuf[0] = bkey.length;
            this.socket.send(intbuf);
            this.socket.send(bkey);
            this.log("connected...");
            // request bytes: magic + keylen
            this.requestBytes(4 /* SizeOf.I32 */ + 4 /* SizeOf.I32 */);
            this.state = RPCServerState.InitHeader;
        }
        /** Handler for raw message. */
        onMessage(event) {
            const buffer = event.data;
            this.buffredBytes += buffer.byteLength;
            this.messageQueue.push(new Uint8Array(buffer));
            this.processEvents();
        }
        /** Process ready events. */
        processEvents() {
            while (this.buffredBytes >= this.pendingBytes && this.pendingBytes != 0) {
                this.onDataReady();
            }
        }
        /** State machine to handle each request */
        onDataReady() {
            switch (this.state) {
                case RPCServerState.InitHeader: {
                    this.handleInitHeader();
                    break;
                }
                case RPCServerState.InitHeaderKey: {
                    this.handleInitHeaderKey();
                    break;
                }
                case RPCServerState.ReceivePacketHeader: {
                    this.currPacketHeader = this.readFromBuffer(8 /* SizeOf.I64 */);
                    const reader = new ByteStreamReader(this.currPacketHeader);
                    this.currPacketLength = reader.readU64();
                    assert(this.pendingBytes === 0);
                    this.requestBytes(this.currPacketLength);
                    this.state = RPCServerState.ReceivePacketBody;
                    break;
                }
                case RPCServerState.ReceivePacketBody: {
                    const body = this.readFromBuffer(this.currPacketLength);
                    assert(this.pendingBytes === 0);
                    assert(this.currPacketHeader !== undefined);
                    this.onPacketReady(this.currPacketHeader, body);
                    break;
                }
                case RPCServerState.WaitForCallback: {
                    assert(this.pendingBytes === 0);
                    break;
                }
                default: {
                    throw new Error("Cannot handle state " + this.state);
                }
            }
        }
        onPacketReady(header, body) {
            if (this.inst === undefined) {
                // initialize server.
                const reader = new ByteStreamReader(body);
                reader.readU32();
                Uint8ArrayToString(reader.readByteArray());
                const nargs = reader.readU32();
                // nargs=0 means no session_constructor_args (LocalSession request).
                // WASM RPC requires ["rpc.WasmSession", wasm_binary]. Wait for proper init.
                if (nargs === 0) {
                    this.log("Received LocalSession init (nargs=0), waiting for WasmSession init...");
                    this.requestBytes(8 /* SizeOf.I64 */);
                    this.state = RPCServerState.ReceivePacketHeader;
                    return;
                }
                const args = [];
                for (let i = 0; i < nargs; ++i) {
                    const typeIndex = reader.readU32();
                    if (typeIndex === 8 /* TypeIndex.kTVMFFIRawStr */) {
                        const str = Uint8ArrayToString(reader.readByteArray());
                        args.push(str);
                    }
                    else if (typeIndex === 65 /* TypeIndex.kTVMFFIStr */) {
                        reader.readU32(); // skip duplicate type_index
                        const str = Uint8ArrayToString(reader.readByteArray());
                        args.push(str);
                    }
                    else if (typeIndex === 9 /* TypeIndex.kTVMFFIByteArrayPtr */) {
                        args.push(reader.readByteArray());
                    }
                    else if (typeIndex === 66 /* TypeIndex.kTVMFFIBytes */) {
                        reader.readU32(); // skip duplicate type_index
                        args.push(reader.readByteArray());
                    }
                    else {
                        throw new Error("cannot support type index " + typeIndex);
                    }
                }
                this.onInitServer(args, header, body);
            }
            else {
                assert(this.serverRecvData !== undefined);
                this.serverRecvData(header, body);
                this.requestBytes(8 /* SizeOf.I64 */);
                this.state = RPCServerState.ReceivePacketHeader;
            }
        }
        /** Event handler during server initialization. */
        onInitServer(args, header, body) {
            // start the server
            assert(args[0] === "rpc.WasmSession");
            assert(this.pendingBytes === 0);
            const asyncInitServer = () => __awaiter(this, void 0, void 0, function* () {
                assert(args[1] instanceof Uint8Array);
                const inst = yield instantiate(args[1].buffer, this.getImports(), this.logger);
                try {
                    const output = yield detectGPUDevice();
                    if (output !== undefined) {
                        const label = "WebGPU: " + output.adapterInfo.description;
                        this.log("Initialize GPU device: " + label);
                        inst.initWebGPU(output.device);
                    }
                    else {
                        this.log("Cannot find WebGPU device in the env");
                    }
                }
                catch (err) {
                    this.log("Cannnot initialize WebGPU, " + err.toString());
                }
                this.inst = inst;
                // begin scope to allow handling of objects
                this.inst.beginScope();
                if (this.initProgressCallback !== undefined) {
                    this.inst.registerInitProgressCallback(this.initProgressCallback);
                }
                if (this.tensorCacheUrl.length != 0) {
                    if (this.tensorCacheDevice === "cpu") {
                        yield this.inst.fetchTensorCache(this.tensorCacheUrl, this.inst.cpu());
                    }
                    else {
                        assert(this.tensorCacheDevice === "webgpu");
                        yield this.inst.fetchTensorCache(this.tensorCacheUrl, this.inst.webgpu());
                    }
                }
                assert(this.inst !== undefined);
                if (this.asyncOnServerLoad !== undefined) {
                    yield this.asyncOnServerLoad(this.inst);
                }
                const fcreate = this.inst.getGlobalFunc("rpc.CreateEventDrivenServer");
                const messageHandler = fcreate((cbytes) => {
                    assert(this.inst !== undefined);
                    if (this.socket.readyState === 1) {
                        // WebSocket will automatically close the socket
                        // if we burst send data that exceeds its internal buffer
                        // wait a bit before we send next one.
                        const sendDataWithCongestionControl = () => __awaiter(this, void 0, void 0, function* () {
                            const packetSize = 4 << 10;
                            const maxBufferAmount = 4 * packetSize;
                            const waitTimeMs = 20;
                            for (let offset = 0; offset < cbytes.length; offset += packetSize) {
                                const end = Math.min(offset + packetSize, cbytes.length);
                                while (this.socket.bufferedAmount >= maxBufferAmount) {
                                    yield new Promise((r) => setTimeout(r, waitTimeMs));
                                }
                                this.socket.send(cbytes.slice(offset, end));
                            }
                        });
                        // Chain up the pending send so that the async send is always in-order.
                        this.pendingSend = this.pendingSend.then(sendDataWithCongestionControl);
                        // Directly return since the data are "sent" from the caller's pov.
                        return this.inst.scalar(cbytes.length, "int32");
                    }
                    else {
                        return this.inst.scalar(0, "int32");
                    }
                }, this.name, this.key);
                // message handler should persist across RPC runs
                this.globalObjects.push(this.inst.detachFromCurrentScope(messageHandler));
                const writeFlag = this.inst.scalar(3, "int32");
                this.serverRecvData = (header, body) => {
                    if (messageHandler(header, writeFlag) === 0) {
                        this.socket.close();
                    }
                    if (messageHandler(body, writeFlag) === 0) {
                        this.socket.close();
                    }
                };
                // Forward the same init sequence to the wasm RPC.
                // The RPC will look for "rpc.wasmSession"
                // and we will redirect it to the correct local session.
                // register the callback to redirect the session to local.
                const flocal = this.inst.getGlobalFunc("wasm.LocalSession");
                const localSession = flocal();
                assert(localSession instanceof Module);
                this.inst.registerFunc("rpc.WasmSession", (_args) => {
                    return localSession;
                });
                messageHandler(header, writeFlag);
                messageHandler(body, writeFlag);
                this.log("Finish initializing the Wasm Server..");
                this.requestBytes(8 /* SizeOf.I64 */);
                this.state = RPCServerState.ReceivePacketHeader;
                // call process events in case there are bufferred data.
                this.processEvents();
                // recycle all values.
                this.inst.endScope();
            });
            this.state = RPCServerState.WaitForCallback;
            asyncInitServer();
        }
        log(msg) {
            this.logger(this.name + msg);
        }
        handleInitHeader() {
            const reader = new ByteStreamReader(this.readFromBuffer(4 /* SizeOf.I32 */ * 2));
            const magic = reader.readU32();
            if (magic === RPC_MAGIC + 1) {
                throw new Error("key: " + this.key + " has already been used in proxy");
            }
            else if (magic === RPC_MAGIC + 2) {
                throw new Error("RPCProxy do not have matching client key " + this.key);
            }
            assert(magic === RPC_MAGIC, this.url + " is not an RPC Proxy");
            this.remoteKeyLength = reader.readU32();
            assert(this.pendingBytes === 0);
            this.requestBytes(this.remoteKeyLength);
            this.state = RPCServerState.InitHeaderKey;
        }
        handleInitHeaderKey() {
            Uint8ArrayToString(this.readFromBuffer(this.remoteKeyLength));
            assert(this.pendingBytes === 0);
            this.requestBytes(8 /* SizeOf.I64 */);
            this.state = RPCServerState.ReceivePacketHeader;
        }
        checkLittleEndian() {
            const a = new ArrayBuffer(4);
            const b = new Uint8Array(a);
            const c = new Uint32Array(a);
            b[0] = 0x11;
            b[1] = 0x22;
            b[2] = 0x33;
            b[3] = 0x44;
            assert(c[0] === 0x44332211, "RPCServer little endian to work");
        }
        requestBytes(nbytes) {
            this.pendingBytes += nbytes;
        }
        readFromBuffer(nbytes) {
            const ret = new Uint8Array(nbytes);
            let ptr = 0;
            while (ptr < nbytes) {
                assert(this.messageQueue.length != 0);
                const nleft = nbytes - ptr;
                if (this.messageQueue[0].byteLength <= nleft) {
                    const buffer = this.messageQueue.shift();
                    ret.set(buffer, ptr);
                    ptr += buffer.byteLength;
                }
                else {
                    const buffer = this.messageQueue[0];
                    ret.set(buffer.slice(0, nleft), ptr);
                    this.messageQueue[0] = buffer.slice(nleft, buffer.byteLength);
                    ptr += nleft;
                }
            }
            this.buffredBytes -= nbytes;
            this.pendingBytes -= nbytes;
            return ret;
        }
    }

    exports.ArtifactCache = ArtifactCache;
    exports.ArtifactCrossOriginStorageCache = ArtifactCrossOriginStorageCache;
    exports.ArtifactIndexedDBCache = ArtifactIndexedDBCache;
    exports.ArtifactOPFSCache = ArtifactOPFSCache;
    exports.CacheState = CacheState;
    exports.DLDataType = DLDataType;
    exports.DLDevice = DLDevice;
    exports.Instance = Instance;
    exports.LRUCache = LRUCache;
    exports.LinearCongruentialGenerator = LinearCongruentialGenerator;
    exports.Module = Module;
    exports.RPCServer = RPCServer;
    exports.Scalar = Scalar;
    exports.TVMArray = TVMArray;
    exports.TVMObject = TVMObject;
    exports.Tensor = Tensor;
    exports.VirtualMachine = VirtualMachine;
    exports.assert = assert;
    exports.createArtifactCache = createArtifactCache;
    exports.createPolyfillWASI = createPolyfillWASI;
    exports.deleteTensorCache = deleteTensorCache;
    exports.detectGPUDevice = detectGPUDevice;
    exports.hasTensorInCache = hasTensorInCache;
    exports.instantiate = instantiate;
    exports.wasmPath = wasmPath;

}));
