const mongoose = require('mongoose');
const bcrypt = require('bcryptjs');

// ✅ Replace with your actual MongoDB connection string
const MONGO_URI = 'mongodb+srv://TharushaHeshan:1530482mongodb@cluster0.vdjzbdo.mongodb.net/inventory?retryWrites=true&w=majority&appName=Cluster0';

// ✅ Correct schema with proper types
const userSchema = new mongoose.Schema({
  username: { type: String, required: true, unique: true },
  password: { type: String, required: true }
});

const User = mongoose.model('User', userSchema);

// ✅ Function to create admin user
async function createAdmin() {
  try {
    await mongoose.connect(MONGO_URI);
    console.log('✅ Connected to MongoDB');

    // Check if admin already exists
    const existingAdmin = await User.findOne({ username: 'admin' });
    if (existingAdmin) {
      console.log('⚠️ Admin user already exists.');
      await mongoose.disconnect();
      return;
    }

    // Hash the password
    const hashedPassword = await bcrypt.hash('admin1234', 10); // You can set your own password

    const adminUser = new User({
      username: 'Thilakshi',
      password: hashedPassword
    });

    await adminUser.save();
    console.log('✅ Admin user created successfully');
    await mongoose.disconnect();
  } catch (err) {
    console.error('❌ Error creating admin user:', err);
  }
}

createAdmin();
