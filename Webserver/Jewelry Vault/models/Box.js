const mongoose = require('mongoose');

const boxSchema = new mongoose.Schema({
  name: String,
  address: String,
  stored: String,
  ship: String,
  slotIndex: { type: Number, required: true, unique: true }
});

module.exports = mongoose.model('Box', boxSchema);


