const mongoose = require('mongoose');

const forkSchema = new mongoose.Schema({
  carrying: Boolean,
  operation: String,
  boxName: String,
  boxAddress: String,
  slot: Number,       // <-- Make sure this is here
  storedDate: String,
  shippingDate: String
});


module.exports = mongoose.model('Fork', forkSchema);
