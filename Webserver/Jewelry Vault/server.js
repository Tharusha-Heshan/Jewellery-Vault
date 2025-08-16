const express = require('express');
const mongoose = require('mongoose');
const cors = require('cors');
const bcrypt = require('bcryptjs');
const path = require('path');

// Models
const Fork = require('./models/Fork');
const Box = require('./models/Box');
const User = require('./models/User');
const Belt = require('./models/Belt');

const app = express();
const http = require('http');
const server = http.createServer(app);
const { Server } = require('socket.io');
const io = new Server(server, {
  cors: { origin: '*' }
});

let currentMode = 'store';

// ✅ MongoDB Connection
const MONGO_URI = 'mongodb+srv://TharushaHeshan:1530482mongodb@cluster0.vdjzbdo.mongodb.net/inventory?retryWrites=true&w=majority&appName=Cluster0';

mongoose.connect(MONGO_URI)
  .then(() => console.log('✅ MongoDB Connected'))
  .catch(err => console.error('❌ MongoDB Connection Error:', err));

  mongoose.connection.once('open', () => {
    const boxCollection = mongoose.connection.collection('boxes');
  
    const changeStream = boxCollection.watch();
  
    changeStream.on('change', (change) => {
      console.log('📦 Change detected in boxes:', change);
  
      if (change.operationType === 'delete') {
        const deletedId = change.documentKey._id;
        io.emit('boxDeleted', deletedId); // <-- broadcast to frontend
        console.log('📡 Emitted boxDeleted (change stream):', deletedId);
      }
  
      if (change.operationType === 'insert') {
        const newBox = change.fullDocument;
        io.emit('boxAdded', newBox);
        console.log('📡 Emitted boxAdded (change stream):', newBox);
      }
    });
  });
  
  
// ✅ Middleware
app.use(cors());
app.use(express.json()); // To parse JSON request body

// ✅ Serve login.html on root
/*app.get('/', (req, res) => {
  res.sendFile(path.join(__dirname, 'public', 'login.html'));
});*/

// ✅ Serve static files
app.use(express.static(path.join(__dirname, 'public')));

// ✅ Socket.IO handling
io.on('connection', (socket) => {
  console.log('🔌 A client connected');

  // Send current mode to this newly connected client immediately
  socket.emit('modeChanged', currentMode);

  // Listen for mode changes from clients
  socket.on('modeChange', (mode) => {
    if (mode === 'store' || mode === 'retrieve') {
      currentMode = mode;
      console.log('📡 Mode changed to:', currentMode);

      // Broadcast new mode to all clients
      io.emit('modeChanged', currentMode);
    } else {
      console.warn('⚠️ Invalid mode received:', currentMode);
    }
  });

  socket.on('disconnect', () => {
    console.log('❌ A client disconnected');
  });
});

app.get('/api/mode', (req, res) => {
  res.json({ mode: currentMode });
});


// ✅ User Registration
app.post('/api/register', async (req, res) => {
  const { username, password } = req.body;
  try {
    const existingUser = await User.findOne({ username });
    if (existingUser) return res.status(400).json({ error: 'Username already exists' });

    const hashedPassword = await bcrypt.hash(password, 10);
    const newUser = new User({ username, password: hashedPassword });
    await newUser.save();

    res.status(201).json({ message: 'User registered successfully' });
  } catch (err) {
    console.error('❌ Registration error:', err);
    res.status(500).json({ error: 'Server error during registration' });
  }
});

// ✅ User Login
app.post('/api/login', async (req, res) => {
  const { username, password } = req.body;
  try {
    const user = await User.findOne({ username });
    if (!user) return res.status(400).json({ error: 'Invalid credentials' });

    const isMatch = await bcrypt.compare(password, user.password);
    if (!isMatch) return res.status(400).json({ error: 'Invalid credentials' });

    res.status(200).json({ message: 'Login success', username: user.username });
  } catch (err) {
    console.error('❌ Login error:', err);
    res.status(500).json({ error: 'Server error during login' });
  }
});

// ✅ Get or Update Belt Count
app.get('/api/belt', async (req, res) => {
  try {
    let belt = await Belt.findOne();
    if (!belt) {
      belt = await Belt.create({ boxCount: 0 }); // ✅ correct field
    }
    res.json({ boxCount: belt.boxCount });
  } catch (err) {
    console.error('❌ Failed to get belt count:', err);
    res.status(500).json({ error: 'Server error' });
  }
});

// POST /api/belt/increment
app.post('/api/belt/increment', async (req, res) => {
  try {
    let belt = await Belt.findOne();
    if (!belt) {
      belt = new Belt({ boxCount: 0 });
    }

    belt.boxCount += 1;
    await belt.save();

    // Emit the updated count to frontend
    io.emit('beltUpdated', { boxCount: belt.boxCount });

    res.json({ boxCount: belt.boxCount });
  } catch (err) {
    console.error(err);
    res.status(500).send('Server Error');
  }
});


// Example route for /api/belt
app.post('/api/belt', async (req, res) => {
  const { boxCount } = req.body;

  if (typeof boxCount !== 'number') {
    return res.status(400).json({ message: 'Invalid boxCount' });
  }

  try {
    let belt = await Belt.findOne();

    if (belt) {
      belt.boxCount = boxCount;
      await belt.save();
    } else {
      belt = new Belt({ boxCount });
      await belt.save();
    }
    
    // ✅ Emit after save
    io.emit('beltUpdated', { boxCount: belt.boxCount });
    res.json({ message: belt ? 'Belt count updated' : 'New belt created', boxCount });
    
  } catch (err) {
    console.error('❌ Failed to update belt count:', err);
    res.status(500).json({ error: 'Server error' });
  }
});

app.get('/esp/belt-count', async (req, res) => {
  try {
    const belt = await Belt.findOne();
    const count = belt?.boxCount ?? 0;

    res.json({ count });
  } catch (err) {
    console.error('❌ Failed to fetch belt count for ESP32:', err);
    res.status(500).send('0');
  }
});

app.post('/api/belt/decrement', async (req, res) => {
  try {
    let belt = await Belt.findOne();

    if (!belt) {
      belt = new Belt({ boxCount: 0 });
    }

    if (belt.boxCount > 0) {
      belt.boxCount -= 1;
      await belt.save();

      // Emit updated count to frontend
      io.emit('beltUpdated', { boxCount: belt.boxCount });

      res.json({ boxCount: belt.boxCount });
    } else {
      res.status(400).json({ error: 'Belt count is already 0' });
    }
  } catch (err) {
    console.error('❌ Failed to decrement belt count:', err);
    res.status(500).send('Server Error');
  }
});

// Update existing fork with QR data including slot
app.post('/api/fork', async (req, res) => {
  const { name, address, stored, ship, slot, carrying, operation } = req.body;

  console.log('📥 Incoming Fork Data:', { name, address, stored, ship, slot, carrying, operation });

  // Validate required fields
  if (!name || !address || !stored || !ship || !operation) {
    return res.status(400).json({ error: 'Missing required fields' });
  }

  // Validate slot (must be a number)
  if (slot === undefined || slot === null || typeof slot !== 'number') {
    return res.status(400).json({ error: 'Missing or invalid slot number' });
  }

  // Validate carrying (must be boolean)
  if (typeof carrying !== 'boolean') {
    return res.status(400).json({ error: 'Invalid or missing "carrying" (must be true or false)' });
  }

  try {
    let fork = await Fork.findOne(); // Assume single fork doc

    if (!fork) {
      fork = new Fork();
    }

    // Assign all values from request
    fork.carrying = carrying;
    fork.operation = operation;
    fork.boxName = name;
    fork.boxAddress = address;
    fork.storedDate = stored;
    fork.shippingDate = ship;
    fork.slot = slot;

    await fork.save();

    res.status(200).json({ message: '✅ Fork data saved/updated successfully', fork });
  } catch (err) {
    console.error('❌ Failed to update fork:', err);
    res.status(500).json({ error: 'Server error' });
  }
});

app.get('/api/fork/slot', async (req, res) => {
  try {
    const fork = await Fork.findOne(); // Only one object exists

    if (!fork || typeof fork.slot !== 'number') {
      return res.status(404).send('0'); // Return '0' if no slot found
    }

    res.send(fork.slot.toString());
  } catch (err) {
    console.error('❌ Error fetching slot:', err);
    res.status(500).send('0');
  }
});

// ✅ Get all boxes
app.get('/api/boxes', async (req, res) => {
  try {
    const boxes = await Box.find();
    res.json(boxes);
  } catch (err) {
    console.error('❌ Get boxes error:', err);
    res.status(500).json({ error: 'Server error' });
  }
});

// ✅ Add new box
app.post('/api/boxes', async (req, res) => {
  try {
      console.log('📦 Attempting to move data from Fork to Box');

      // Step 1: Find the Fork document first. This is crucial for variable scope.
      const fork = await Fork.findOne();
      
      // Check if fork data exists and if the fork is carrying a box
      if (!fork || !fork.carrying || !fork.boxName) {
          console.log('❌ Fork is not carrying data or no fork document found.');
          return res.status(400).json({ error: 'No data to move from fork, or fork is not carrying' });
      }

      // Step 2: Find the next available slot
      const occupiedSlots = await Box.find().distinct('slotIndex');
      let slotIndex = 0;
      while (occupiedSlots.includes(slotIndex) && slotIndex < 12) {
          slotIndex++;
      }

      if (slotIndex >= 12) {
          console.log('❌ Inventory full. Cannot add new box.');
          return res.status(400).json({ error: 'Inventory full' });
      }

      // Step 3: Create a new Box using the data from the Fork
      const newBox = new Box({
          name: fork.boxName,
          address: fork.boxAddress,
          stored: fork.storedDate,
          ship: fork.shippingDate,
          slotIndex: slotIndex // Assign the calculated slot index
      });

      await newBox.save();
      console.log('✅ New Box created successfully:', newBox);

      // Emit event for new box added
      io.emit('boxAdded', newBox);

      // Step 4: Clear the Fork document fields after successful box save
      fork.boxName = null; // Use correct field names
      fork.boxAddress = null;
      fork.storedDate = null;
      fork.shippingDate = null;
      fork.slot = null;
      fork.carrying = false;
      fork.operation = null;
      await fork.save();
      
      console.log('🧹 Fork document fields and carrying/operation cleared after box save');

      res.status(201).json(newBox);
  } catch (err) {
      console.error('❌ Add box error:', err);
      res.status(500).json({ error: 'Failed to add box' });
  }
});

// ✅ Get a specific box by ID
app.get('/api/boxes/:id', async (req, res) => {
  try {
    const box = await Box.findById(req.params.id);
    if (!box) {
      return res.status(404).json({ error: 'Box not found' });
    }
    res.json(box);
  } catch (err) {
    console.error('❌ Error fetching box by ID:', err);
    res.status(500).json({ error: 'Server error' });
  }
});


// ✅ Delete box
app.delete('/esp/delete-fork-box', async (req, res) => {
  console.log("🛠️ /esp/delete-fork-box triggered");
  try {
    const fork = await Fork.findOne();

    if (!fork || typeof fork.slot !== 'number') {
      return res.status(400).json({ error: 'No slot assigned to fork' });
    }

    const box = await Box.findOneAndDelete({ slotIndex: fork.slot });

    if (!box) {
      return res.status(404).json({ error: 'No box found at that slot' });
    }

    // Emit boxDeleted to frontend
    io.emit('boxDeleted', box._id);

    // Clear Fork document
    fork.slot = null;
    fork.boxName = null;
    fork.boxAddress = null;
    fork.storedDate = null;
    fork.shippingDate = null;
    fork.operation = null;
    fork.carrying = false;
    await fork.save();

    console.log(`✅ Box in slot ${box.slotIndex} deleted & fork cleared`);

    res.json({ message: 'Box deleted and fork cleared', box });
  } catch (err) {
    console.error('❌ Error in /esp/delete-fork-box:', err);
    res.status(500).json({ error: 'Server error while deleting fork box' });
  }
});


// ✅ Get available box slots (0–11 that are empty)
app.get('/api/box/available-slots', async (req, res) => {
  try {
    const totalSlots = 12;
    const occupied = await Box.find().distinct('slotIndex');
    const available = [];

    for (let i = 0; i < totalSlots; i++) {
      if (!occupied.includes(i)) {
        available.push(i);
      }
    }

    res.json({
      availableSlotCount: available.length,
      availableSlots: available
    });
  } catch (err) {
    console.error('❌ Failed to get available slots:', err);
    res.status(500).json({ error: 'Server error' });
  }
});


app.get('/api/fork', async (req, res) => {
  try {
    let fork = await Fork.findOne();

    if (!fork) {
      fork = await Fork.create({
        carrying: false,
        slot: null,
        operation: null,
        boxName: null,
        boxAddress: null,
        storedDate: null,
        shippingDate: null
      });
    }

    res.json({
      carrying: fork.carrying,
      slot: fork.slot,
      operation: fork.operation,
      name: fork.boxName,
      address: fork.boxAddress,
      stored: fork.storedDate,
      ship: fork.shippingDate
    });
  } catch (err) {
    console.error('❌ Failed to get fork:', err);
    res.status(500).json({ error: 'Failed to get fork data' });
  }
});


app.post('/api/fork/pick/:boxId', async (req, res) => {
  try {
    const boxId = req.params.boxId;
    const operation = req.body.operation;

    if (!['store', 'retrieve', 'null'].includes(operation)) {
      return res.status(400).json({ error: 'Invalid operation. Must be "store" or "retrieve".' });
    }

    const box = await Box.findById(boxId);
    if (!box) return res.status(404).json({ error: 'Box not found' });

    let fork = await Fork.findOne();
    if (!fork) fork = new Fork();

    fork.carrying = true;
    fork.box = box._id;
    fork.operation = operation;

    await fork.save();
    res.json({ message: 'Fork picked up box', fork });
  } catch (err) {
    console.error('❌ Error picking up box:', err);
    res.status(500).json({ error: 'Failed to pick box' });
  }
});

// server.js
app.get('/api/boxes/slot/:slotIndex', async (req, res) => {
  try {
    const slotIndex = parseInt(req.params.slotIndex, 10);
    if (isNaN(slotIndex)) {
      return res.status(400).json({ error: 'Invalid slot index' });
    }

    const box = await Box.findOne({ slotIndex });
    if (!box) {
      return res.status(404).json({ error: 'Box not found for this slot' });
    }

    res.json(box);
  } catch (err) {
    console.error('❌ Error fetching box by slot:', err);
    res.status(500).json({ error: 'Server error' });
  }
});


app.post('/api/fork/drop', async (req, res) => {
  try {
    let fork = await Fork.findOne();
    if (!fork) fork = new Fork();

    fork.carrying = false;
    fork.operation = null;
    fork.boxName = null;
    fork.boxAddress = null;
    fork.slot = null;
    fork.storedDate = null;
    fork.shippingDate = null;

    await fork.save();
    res.json({ message: '✅ Fork dropped the box and cleared data', fork });
  } catch (err) {
    console.error('❌ Error dropping box:', err);
    res.status(500).json({ error: 'Failed to drop box' });
  }
});

const PORT = 3000;
server.listen(PORT,'0.0.0.0', () => {
  console.log(`🚀 Server running at http://localhost:${PORT}`);
});