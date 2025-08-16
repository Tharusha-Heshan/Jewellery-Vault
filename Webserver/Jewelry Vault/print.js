// printBoxes.js

const mongoose = require('mongoose');

// Replace this with your actual MongoDB connection URI
const MONGO_URI = 'mongodb+srv://TharushaHeshan:1530482mongodb@cluster0.vdjzbdo.mongodb.net/inventory?retryWrites=true&w=majority&appName=Cluster0';

// Define the Box schema
const boxSchema = new mongoose.Schema({
  name: String,
  address: String,
  stored: String,
  ship: String,
  slotIndex: Number,
});

// Create the model
const Box = mongoose.model('Box', boxSchema);

// Connect to MongoDB and fetch boxes
mongoose.connect(MONGO_URI, { useNewUrlParser: true, useUnifiedTopology: true })
  .then(async () => {
    console.log('✅ Connected to MongoDB');
    
    const boxes = await Box.find({});
    
    if (boxes.length === 0) {
      console.log('⚠️ No boxes found in the database.');
    } else {
      console.log('📦 Boxes in database:');
      boxes.forEach((box, index) => {
        console.log(`\nBox ${index + 1}`);
        console.log(`Name: ${box.name}`);
        console.log(`Address: ${box.address}`);
        console.log(`Stored Date: ${box.stored}`);
        console.log(`Ship Date: ${box.ship}`);
        console.log(`Slot Index: ${box.slotIndex}`);
      });
    }

    mongoose.connection.close();
  })
  .catch(err => {
    console.error('❌ Error connecting to MongoDB:', err.message);
  });
